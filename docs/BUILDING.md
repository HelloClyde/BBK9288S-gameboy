# 构建与验证

## 固定依赖

`sdk/` 固定为 `HelloClyde/BBK9288S-sdk` 的 `b5101489ac9524f5e75e3ca9115bf69a36861906`。工具链为 SDK 锁定的 Windows S1C33 LLVM，使用 GNU33 ABI。`sdk/dependencies.lock.json` 固定工具链和 QEMU 的版本及 SHA-256。

在 Windows 上用有 SDK 读取权限的账号登录 GitHub CLI。克隆应用仓库并初始化子模块后，按 [README](../README.md) 构建。离线时可将锁定的两个依赖 ZIP 放在同一目录，运行 `python sdk/tools/bootstrap.py --from-dir <目录>`。已有工具链可用 `python build.py --toolchain <目录>` 或 `BBK9288S_TOOLCHAIN` 指定。

构建时在临时目录内给 SDK 应用本项目的 [小补丁](../tools/sdk-9288s.patch)。固定子模块保持可直接更新和核对。`build/native/build-report.json` 记录 D300、链接映像和工具链。`python build.py --stage-dir <目录>` 可单独构建验证用副本。

## 资源与测试

- 诊断 ROM、图标与界面字模已生成并随源码收录。用 Pillow 和 `python tools/generate_assets.py` 重建诊断 ROM 和图标。重新生成字模时使用 `--font <字体文件>`，来源和再分发许可需与生成文件对应。
- 宿主回归使用 GCC 和 Pillow。执行 `python tools/test.py`。如已获取 Peanut-GB 上游 `d0bcca771c83a2638c93a9ae61f3d51f226dc905` 的检出，可追加 `--upstream <目录>` 检查官方 CPU 和 LCD 测试。
- 原生视频组件用 `python tools/test_native_video.py` 在固定的 QEMU S1C33 上执行。无需固件和 NAND，覆盖像素打包、对齐、批量搬屏及缓冲区边界。

## Actions

`CI` 在推送 `main` 和拉取请求时跑宿主回归。手动运行 `CI` 可同时验证 D300 编译、原生视频组件和安装包。标签 `v` 加 [VERSION](../VERSION) 的版本号触发预发布，使用同一 runner 验证并上传 `gameboy.exe`、安装 ZIP 和校验文件。

原生作业使用仓库的 `SDK_READ_TOKEN`，只需对 `HelloClyde/BBK9288S-sdk` 有 Contents 读取权限，用于取固定子模块和私有依赖。公开应用仓库后，能够读应用源码的访客仍需相应 SDK 构建权限。宋体字模的来源与分发边界见 [NOTICE.md](../NOTICE.md)。
