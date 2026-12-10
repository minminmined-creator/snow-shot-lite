#ifndef SNOW_DIAGNOSTICS_PRODUCT
#define SNOW_DIAGNOSTICS_PRODUCT "Snow Shot"
#endif

// SPDX-License-Identifier: GPL-3.0-or-later
#include "diagnosticsbridge.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

#ifdef _WIN32
#include <Windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif

namespace {
constexpr size_t kEmergencyRecordLimit = 16 * 1024;
constexpr size_t kEmergencyBudget = 64 * 1024;
#ifdef _WIN32
constexpr int kFatalExitCode = 0xE0534E4F;
constexpr int kAppExitCode = 0x40000015; // STATUS_FATAL_APP_EXIT
#else
constexpr int kFatalExitCode = 3;
constexpr int kAppExitCode = 3;
#endif

std::array<char, 64> sessionIdentity{};
std::atomic<bool> fatalEntered{false};
std::atomic<size_t> breadcrumbIndex{0};
std::array<std::array<char, 1024>, 16> breadcrumbs{};
std::array<std::atomic<bool>, 16> breadcrumbBusy{};

#ifdef _WIN32
std::atomic<HANDLE> emergencyHandle{INVALID_HANDLE_VALUE};
std::atomic<unsigned> emergencyUsers{0};
std::atomic<size_t> emergencyBytes{0};

std::wstring wide(const char* value) {
    if (value == nullptr || *value == '\0')
        return {};
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1, nullptr, 0);
    if (count <= 0)
        return {};
    std::wstring result(static_cast<size_t>(count), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1, result.data(), count);
    result.pop_back();
    return result;
}

unsigned long currentProcessId() noexcept {
    return static_cast<unsigned long>(GetCurrentProcessId());
}

void emergencyWrite(const char* record, size_t length) noexcept {
    emergencyUsers.fetch_add(1);
    const HANDLE handle = emergencyHandle.load();
    if (handle != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(handle, record, static_cast<DWORD>(length), &written, nullptr);
        FlushFileBuffers(handle);
    }
    emergencyUsers.fetch_sub(1);
}

void closeEmergency(HANDLE handle) {
    if (handle == INVALID_HANDLE_VALUE)
        return;
    // Rotation retires a handle after native writes already in flight finish.
    while (emergencyUsers.load() != 0)
        std::this_thread::yield();
    CloseHandle(handle);
}

void writeStderr(const char* record, size_t length) noexcept {
    const HANDLE handle = GetStdHandle(STD_ERROR_HANDLE);
    if (handle == INVALID_HANDLE_VALUE || handle == nullptr)
        return;
    DWORD written = 0;
    static_cast<void>(WriteFile(handle, record, static_cast<DWORD>(length), &written, nullptr));
}

std::array<char, 40> utcTimestamp() noexcept {
    SYSTEMTIME time{};
    GetSystemTime(&time);
    std::array<char, 40> result{};
    std::snprintf(result.data(), result.size(), "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ",
                  time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond,
                  time.wMilliseconds);
    return result;
}

[[noreturn]] void terminateNow(int code) noexcept {
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(code));
    std::abort(); // Unreachable on Windows; satisfies noreturn.
}
#else
std::atomic<int> emergencyHandle{-1};
std::atomic<unsigned> emergencyUsers{0};
std::atomic<size_t> emergencyBytes{0};

unsigned long currentProcessId() noexcept {
    return static_cast<unsigned long>(getpid());
}

void emergencyWrite(const char* record, size_t length, bool sync = true) noexcept {
    emergencyUsers.fetch_add(1);
    const int fd = emergencyHandle.load();
    if (fd >= 0) {
        while (length != 0) {
            const ssize_t written = write(fd, record, length);
            if (written < 0 && errno == EINTR)
                continue;
            if (written <= 0)
                break;
            record += written;
            length -= static_cast<size_t>(written);
        }
        if (sync)
            fsync(fd);
    }
    emergencyUsers.fetch_sub(1);
}

void closeEmergency(int fd) {
    if (fd < 0)
        return;
    while (emergencyUsers.load() != 0)
        std::this_thread::yield();
    close(fd);
}

void writeStderr(const char* record, size_t length) noexcept {
    const int flags = fcntl(STDERR_FILENO, F_GETFL);
    if (flags < 0 || fcntl(STDERR_FILENO, F_SETFL, flags | O_NONBLOCK) < 0)
        return;
#ifdef __APPLE__
    if (fcntl(STDERR_FILENO, F_SETNOSIGPIPE, 1) == 0)
#endif
        static_cast<void>(write(STDERR_FILENO, record, length));
    fcntl(STDERR_FILENO, F_SETFL, flags);
}

std::array<char, 40> utcTimestamp() noexcept {
    std::array<char, 40> result{};
    const time_t now = time(nullptr);
    struct tm parts{};
    gmtime_r(&now, &parts);
    std::snprintf(result.data(), result.size(), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                  parts.tm_year + 1900, parts.tm_mon + 1, parts.tm_mday, parts.tm_hour,
                  parts.tm_min, parts.tm_sec);
    return result;
}

[[noreturn]] void terminateNow(int code) noexcept {
    _exit(code);
}

struct SignalEvent {
    int number;
    const char* name;
};
constexpr SignalEvent kFatalSignals[]{{SIGABRT, "SIGABRT"},
                                      {SIGBUS, "SIGBUS"},
                                      {SIGFPE, "SIGFPE"},
                                      {SIGILL, "SIGILL"},
                                      {SIGSEGV, "SIGSEGV"}};
std::atomic_flag fatalRecorded;

void recordSignal(int signal, siginfo_t*, void*) noexcept {
    struct sigaction action{};
    action.sa_handler = SIG_DFL;
    sigemptyset(&action.sa_mask);
    if (sigaction(signal, &action, nullptr) != 0)
        _exit(128 + signal);
    if (!fatalRecorded.test_and_set()) {
        const char* name = "";
        for (const auto& event : kFatalSignals) {
            if (event.number == signal) {
                name = event.name;
                break;
            }
        }
        char record[192];
        const int length =
            std::snprintf(record, sizeof(record),
                          "{\"level\":\"FATAL\",\"event\":\"posix.signal.%s\",\"pid\":%lu,"
                          "\"time_unix\":%lld}\n",
                          name, currentProcessId(), static_cast<long long>(time(nullptr)));
        if (length > 0)
            emergencyWrite(record, static_cast<size_t>(length), false);
    }
    // A synchronous hardware fault recurs at the same instruction after returning.
    _exit(128 + signal);
}

void installSignals(bool install) {
    for (const auto& event : kFatalSignals) {
        struct sigaction current{};
        if (sigaction(event.number, nullptr, &current) != 0)
            continue;
        struct sigaction action{};
        sigemptyset(&action.sa_mask);
        if (install && current.sa_handler == SIG_DFL) {
            action.sa_sigaction = recordSignal;
            action.sa_flags = SA_SIGINFO;
        } else if (!install && (current.sa_flags & SA_SIGINFO) &&
                   current.sa_sigaction == recordSignal) {
            action.sa_handler = SIG_DFL;
        } else {
            continue;
        }
        sigaction(event.number, &action, nullptr);
    }
}
#endif

void writeFatalRecord(const char* event) noexcept {
    const auto stamp = utcTimestamp();
    std::array<char, 1024> record{};
    const int length = std::snprintf(
        record.data(), record.size(),
        "{\"time\":\"%s\",\"level\":\"FATAL\",\"category\":\"snow_shot.runtime\",\"event\":\"%s\","
        "\"pid\":%lu,\"session\":\"%s\"}\n",
        stamp.data(), event, currentProcessId(), sessionIdentity.data());
    if (length > 0 && static_cast<size_t>(length) < record.size())
        emergencyWrite(record.data(), static_cast<size_t>(length));
}

void captureFatal(const char* event, int exitCode) noexcept {
    if (fatalEntered.exchange(true)) {
        terminateNow(exitCode);
        return;
    }
    char marker[160]{};
    const int markerLength =
        std::snprintf(marker, sizeof(marker), "snow.diagnostics: fatal %s\n", event);
    if (markerLength > 0 && static_cast<size_t>(markerLength) < sizeof(marker))
        writeStderr(marker, static_cast<size_t>(markerLength));
    writeFatalRecord(event);
#ifndef _WIN32
    fatalRecorded.test_and_set();
#endif
    terminateNow(exitCode);
}

void terminateHandler() noexcept {
    captureFatal("cpp.terminate", kFatalExitCode);
}
} // namespace

void snow_diag_prepare(const char* session, const char* version, const char* revision) {
    static_cast<void>(version);
    static_cast<void>(revision);
    std::snprintf(sessionIdentity.data(), sessionIdentity.size(), "%s", session ? session : "");
    static std::once_flag installed;
    std::call_once(installed, [] {
        std::set_terminate(terminateHandler);
#ifndef _WIN32
        installSignals(true);
#endif
    });
}

void snow_diag_open_emergency(const char* path) {
    if (path == nullptr)
        return;
#ifdef _WIN32
    const std::wstring native = wide(path);
    if (native.empty())
        return;
    const HANDLE handle =
        CreateFileW(native.c_str(), FILE_APPEND_DATA,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return;
    LARGE_INTEGER size{};
    emergencyBytes.store(GetFileSizeEx(handle, &size) ? static_cast<size_t>(size.QuadPart) : 0);
    closeEmergency(emergencyHandle.exchange(handle));
#else
    const int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0600);
    if (fd < 0)
        return;
    struct stat info{};
    emergencyBytes.store(fstat(fd, &info) == 0 && info.st_size > 0
                             ? static_cast<size_t>(info.st_size)
                             : 0);
    closeEmergency(emergencyHandle.exchange(fd));
#endif
}

void snow_diag_emergency(const char* record, size_t length) {
    const size_t count = std::min(length, kEmergencyRecordLimit);
    if (emergencyBytes.fetch_add(count) < kEmergencyBudget)
        emergencyWrite(record, count);
}

void snow_diag_fatal(const char* event) {
    writeFatalRecord(event);
}

void snow_diag_qt_fatal(const char* event, const char* location, size_t length) {
    static_cast<void>(location);
    static_cast<void>(length);
    captureFatal(event, kAppExitCode);
}

void snow_diag_breadcrumb(const char* record, size_t length) {
    const size_t index = breadcrumbIndex.fetch_add(1) % breadcrumbs.size();
    if (breadcrumbBusy[index].exchange(true))
        return;
    auto& slot = breadcrumbs[index];
    const size_t count = std::min(length, slot.size() - 1);
    slot.fill('\0');
    std::memcpy(slot.data(), record, count);
    slot[count] = '\n';
    breadcrumbBusy[index].store(false);
}

void snow_diag_panic(const unsigned char* location, size_t length) {
    static_cast<void>(location);
    static_cast<void>(length);
    captureFatal("runtime.panic", kFatalExitCode);
}

void snow_diag_shutdown(void) {
#ifndef _WIN32
    installSignals(false);
    closeEmergency(emergencyHandle.exchange(-1));
#else
    closeEmergency(emergencyHandle.exchange(INVALID_HANDLE_VALUE));
#endif
}
