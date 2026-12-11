# Snow Shot Lite Local

Green, slim, offline-first fork of [Snow Shot](https://github.com/mg-chao/snow-shot) (GPL-3.0-or-later).
Built from `mg-chao/snow-shot` v1.8.2 source.

本仓库是 Snow Shot 的**绿色瘦身 fork**：去掉自动更新、账号/充值体系、官方收费云服务和崩溃上报，
把识别链路收敛到「本地离线 + 免费在线 + 用户自带 API」，其余截图/标注/贴图/录屏能力保持完整。

## 保留

| 能力 | 说明 |
| --- | --- |
| 区域截图 / 焦点窗口 / 当前显示器 / 延时截图 / 滚动长截图 | 核心 |
| 标注工具（箭头、形状、文字、序号、高亮、模糊等）、编辑已有图片 | 核心 |
| 贴图固定到屏幕、贴图管理、贴图历史 | 核心 |
| 屏幕录制（视频 / GIF / APNG / WebP，系统音频 / 麦克风 / 摄像头） | 核心 |
| **本地离线 OCR**（PP-OCRv6 small + line2para，随包分发，零联网） | 免费识别路径 |
| **本地二维码识别**（WeChat QR 模型随包分发，零联网） | 免费识别路径 |
| **B 站免费翻译**（`free-translation`，无账号、无鉴权） | 免费识别路径 |
| **自定义 AI / 翻译服务**（OpenAI 兼容模型、DeepL/DeepLX/百度/有道） | 用户自带 API |
| 拼图 / 分割 / 全屏画布 / 图片压缩 | 离线工具 |
| MCP（`snow-shot-mcp.exe`） | 可选接入 |

## 已移除

| 模块 | 删除内容 |
| --- | --- |
| 自动更新 | Qt `UpdateService`、Rust `snow-shot-updater`、GitHub/Gitee 发布源、macOS Sparkle、`updates/mode` 设置与「关于」页更新区 |
| 账号体系 | `AccountSessionService`、账号/充值/交易流水页面、Windows DPAPI 凭据存储、微信小程序充值通道 |
| 云设置同步 | `CloudSettingsSyncService`、`_cloud_settings_sync` 配置日志与 322 项跨设备同步白名单 |
| 官方收费云 | `snowshot.top` 全部端点、`snow-shot:vision` 专属模型、表格/公式/文档识别的官方通道、会员额度拦截文案 |
| S3 云上传 | `cloud_upload/*` 配置、AWS4 签名上传、截图/贴图/图片编辑工具栏的「上传到云端」 |
| 崩溃上报 | Crashpad 客户端、`crashpad_handler.exe`、崩溃库读取与上报；仅保留本地运行日志与诊断导出 |
| OCR 在线下载 | ModelScope 模型下载器、OCR 代理配置、下载进度提示；改为纯本地查找 + 完整性校验 |

文档识别（document recognition）只存在于官方服务端，已随官方通道一起关闭。

## 构建

只支持 **Windows x64 + MSVC + 动态 Qt**（不走上游源码自建静态 Qt，避免数小时的 Qt 编译）。
CI 见 [`.github/workflows/lite-windows-x64.yml`](.github/workflows/lite-windows-x64.yml)，
对应 preset `snow-shot-msvc-lite-dynamic`。

CI 每轮做这些事（缺一步都会失败）：

1. 取 `.tools/vcpkg` 为**真 git 仓库**并 `fetch` 到钉住的 baseline —— builtin registry 靠 git 解析 baseline，只拷 `ports/` 不行。
2. 装 Qt 6.12.0：`aqtinstall` 不认 6.12 起的按架构仓库布局，改为解析 `Updates.xml` 的 `DownloadableArchives`，
   归档名带版本戳前缀；解包后**按 `windeployqt.exe` 的位置反推前缀**，不要按层数推算。
3. `cmake --preset snow-shot-msvc-lite-dynamic`，失败自动重试 3 次（vcpkg 下载源码偶发 503，重试会命中本地二进制缓存）。
4. `cmake --build --target snow_shot` —— 失败时用 `/p:BuildProjectReferences=false` 再编一遍，
   一次捞齐应用层全部编译错误（MSBuild 会在依赖库失败处直接中止）。
5. `cmake --build --target snow_shot_mcp_build` —— MCP 是 Cargo 目标，`snow_shot_mcp` 只是 IMPORTED 影子，
   不能和 C++ 目标塞进同一次 `--target`。
6. 打包：`windeployqt --compiler-runtime` 拉 Qt 运行时与 VC 运行库 → 拷 vcpkg 动态 DLL →
   拷项目自有 DLL（`snow_shot_image_codec_backend.dll` 在构建树里，不在 vcpkg）→
   从官方 1.8.2 便携包解出 `bin/assets`、`bin/audios`、`share` → 写 `__data_directory`。
7. `scripts/lite-check-imports.py` 解析每个 exe/dll 的 PE 导入表，核对包内或 `System32` 是否满足。
   冒烟测试只报 `0xC0000135`（找不到 DLL）不报名字，这一步负责点名。
8. 冒烟：`snow_shot.exe --distribution-probe` 必须输出 `"channel":"standalone"` 且退出码 0。

vcpkg 二进制缓存约 1.4 GB：缓存命中且开 LTO 时一轮 CI 约 50–60 分钟（`/LTCG` 在链接期重做全局代码生成，比不开 LTO 的 28 分钟长一倍，换来 exe 从 67.4 MB 降到 39.7 MB）；缓存未命中要再多 40 分钟编依赖。

产出 `snow-shot-lite-windows-x64-portable.zip`（约 83 MB），解包后 69 个文件 / 162 MB，含
`bin/snow_shot.exe`、`bin/snow-shot-mcp.exe`、`bin/assets/ocr`、`bin/assets/qrcode`、`bin/audios`、
`bin/__data_directory`（强制便携，数据写在自己目录里）、`share/snow-shot/licenses`。

离线 OCR 运行时与模型直接复用官方 1.8.2 便携包中已签名的 `assets/` 载荷，不重新编译 OCR worker。

## 验证

产物在本机实测（不只是 CI 绿）：

- 导入表自洽：`imports OK: every non-system dependency ships in the package`
- `snow_shot.exe --distribution-probe` → 退出码 0，`{"channel":"standalone",...}`
- `snow-shot-mcp.exe --help` → 退出码 0，打印用法
- `bin/__data_directory` 内容与官方便携版逐字节一致（`portable`），`bin/portable` 目录存在
- 包内**没有** `snow-shot-updater.exe`、`crashpad_handler.exe`

## 已知限制

- 包 162 MB（官方 154 MB）：官方用静态 Qt/静态 CRT，本版是动态链接，
  Qt 与 vcpkg 运行时以 DLL 形式随包分发；换来的是一轮 CI 只需一小时而不是数小时。
- 剪裁 DLL 已验证过不可行：包内 38 个 DLL 全部落在导入闭包内，能砍的只有 0.3 MB，不值得冒动态加载风险。
- 上游测试套件默认关闭（`SNOW_APPS_BUILD_TESTS=OFF`）：部分用例针对已删除的更新器/账号/云上传模块，
  需要逐个剥离后才能重新打开。
- 二进制从 [Releases](https://github.com/minminmined-creator/snow-shot-lite-local/releases) 取（仓库里只有源码，未签名）。
- 与上游无更新关系，不接收上游 rebase；需要跟进上游改动时人工比对。


## 许可

继承上游 GPL-3.0-or-later，见 [`snow_shot/COPYRIGHT`](../snow_shot/COPYRIGHT) 与 `LICENSE.md`。
