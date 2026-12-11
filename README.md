# Snow Shot Lite

Snow Shot 的**绿色瘦身 fork**，基于上游 [mg-chao/snow-shot](https://github.com/mg-chao/snow-shot) v1.8.2 源码裁剪。
上游是免费开源的截图/录屏工具（GPL-3.0）；本仓库只是个人自用的裁剪版本，**不代表上游**，也不提供上游支持。

## 和上游的区别

删掉的都是「常驻后台」或「依赖官方服务器」的部分：

- **自动更新**：Qt `UpdateService`、Rust updater 助手、GitHub/Gitee feed、macOS Sparkle
- **账号与充值**：登录、credits、交易流水、微信小程序充值、云设置同步
- **官方云服务**：`snowshot.top` 全部端点、`snow-shot:vision` 专属模型
- **S3 云上传**：AWS4 签名直传
- **崩溃上报**：Crashpad（只保留本地运行日志与诊断导出）
- **OCR 在线下载**：模型改为随包分发、纯本地加载

保留：截图标注 / 滚动长截图 / 贴图 / 录屏 / 拼图·分割·画布 / 图片压缩，
以及完整的**免费识别路径**——本地离线 PP-OCRv6、本地二维码、B 站免费翻译、自定义 AI 与翻译 API、MCP。

⚠️ 因为官方通道被移除，**表格识别、公式识别、AI 转换只支持你自己配置的视觉模型**；
文档识别依赖官方服务端，本版本直接用不了。

## 下载

见 [Releases](https://github.com/minminmined-creator/snow-shot-lite/releases)。
`*-portable.zip` 解包即用，无需安装：数据（配置、历史、贴图）写在自己目录的 `bin/portable/` 里，
不碰 `%APPDATA%`，删目录即卸载。

## 构建

Windows x64 + MSVC + **动态** Qt 6.12（不源码自建静态 Qt）。GitHub Actions 一轮约 28 分钟：

```
.github/workflows/lite-windows-x64.yml   →  snow-shot-lite-windows-x64-portable.zip
CMakePresets.json                        →  snow-shot-msvc-lite-dynamic
```

踩过的坑、打包细节、验证方法见 [LITE.md](LITE.md)。

## 已知差异

- 包 162 MB（官方 154 MB）：官方静态链接 Qt/CRT，本版动态链接、运行时以 DLL 随包分发；
  换来的是 CI 半小时到一小时，而不是数小时。
- 本版开启 LTO/IPO 与官方 release 同级优化，`snow_shot.exe` 39.7 MB（未开 LTO 时 67.4 MB）。
- 未签名；仅供自用。
- 与上游无同步关系，不接收上游 rebase。

## 许可

继承上游 **GPL-3.0-or-later**。上游版权归 mg-chao 及贡献者所有。
