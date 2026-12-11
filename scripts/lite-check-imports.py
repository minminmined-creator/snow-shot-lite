"""Report DLL imports that no deployed file or system directory can satisfy.

The portable smoke test fails with STATUS_DLL_NOT_FOUND (0xC0000135) without
naming the missing module, so resolve the import graph explicitly.
"""
import struct
import sys
from pathlib import Path

def system_directories():
    import os
    root = os.environ.get("SystemRoot", r"C:\Windows")
    return [Path(root) / "System32", Path(root) / "SysWOW64"]


def read_imports(path):
    data = path.read_bytes()
    if data[:2] != b"MZ":
        return []
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        return []
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    opt_size = struct.unpack_from("<H", data, pe + 20)[0]
    opt = pe + 24
    magic = struct.unpack_from("<H", data, opt)[0]
    pe32plus = magic == 0x20B
    # import directory is entry 1 of the data directories
    dd = opt + (112 if pe32plus else 96)
    imp_rva, _ = struct.unpack_from("<II", data, dd + 8)
    if not imp_rva:
        return []
    sections = []
    sect = opt + opt_size
    for i in range(nsec):
        off = sect + i * 40
        vsize, vaddr, rawsize, rawptr = struct.unpack_from("<IIII", data, off + 8)
        sections.append((vaddr, max(vsize, rawsize), rawptr))
    def to_offset(rva):
        for vaddr, size, rawptr in sections:
            if vaddr <= rva < vaddr + size:
                return rawptr + (rva - vaddr)
        return None
    names = []
    pos = to_offset(imp_rva)
    if pos is None:
        return []
    while True:
        desc = data[pos:pos + 20]
        if len(desc) < 20 or desc == b"\0" * 20:
            break
        name_rva = struct.unpack_from("<I", desc, 12)[0]
        if not name_rva:
            break
        noff = to_offset(name_rva)
        if noff is None:
            break
        end = data.index(b"\0", noff)
        names.append(data[noff:end].decode("ascii", "replace"))
        pos += 20
    return names


def main():
    root = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    present = {p.name.lower() for p in root.rglob("*.dll")}
    system = system_directories()
    missing = {}
    for binary in list(root.rglob("*.exe")) + list(root.rglob("*.dll")):
        for dep in read_imports(binary):
            low = dep.lower()
            if low in present:
                continue
            # API sets are virtual: the loader maps them without a file on disk.
            if low.startswith("api-ms-win") or low.startswith("ext-ms-win"):
                continue
            # Windows supplies the rest; ask the OS rather than trusting a list.
            if any((d / dep).exists() or (d / low).exists() for d in system):
                continue
            missing.setdefault(low, []).append(binary.name)
    if not missing:
        print("imports OK: every non-system dependency ships in the package")
        return 0
    print("unresolved imports: %d" % len(missing))
    for dep, users in sorted(missing.items()):
        print("  %-40s required by %s" % (dep, ", ".join(sorted(set(users))[:4])))
    return 1


if __name__ == "__main__":
    sys.exit(main())
