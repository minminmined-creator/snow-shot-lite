# Snow Shot Lite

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
CI 见 [`.github/workflows/lite-windows-x64.yml`](../.github/workflows/lite-windows-x64.yml)，
对应 preset `snow-shot-msvc-lite-dynamic`。

```powershell
cmake --preset snow-shot-msvc-lite-dynamic -DCMAKE_PREFIX_PATH="C:\Qt\6.12.0\msvc2022_64"
cmake --build build/lite --config Release --target snow_shot --parallel
```

产出 `snow-shot-lite-windows-x64-portable.zip`，内含 `bin/snow_shot.exe`、`bin/snow-shot-mcp.exe`、
`bin/assets/ocr`、`bin/assets/qrcode`、`bin/audios`、`bin/__data_directory`（强制便携，数据写在自己目录里）。

离线 OCR 运行时与模型直接复用官方 1.8.2 便携包中已签名的 `assets/` 载荷，不重新编译 OCR worker。

## 已知限制

- 上游测试套件默认关闭（`SNOW_APPS_BUILD_TESTS=OFF`）：部分用例针对已删除的更新器/账号/云上传模块，
  需要逐个剥离后才能重新打开。
- 本 fork 不发布二进制、不签名，构建产物仅供自用。
- 与上游无更新关系，不接收上游 rebase；需要跟进上游改动时人工比对。

## 许可

继承上游 GPL-3.0-or-later，见 [`snow_shot/COPYRIGHT`](../snow_shot/COPYRIGHT) 与 `LICENSE.md`。
