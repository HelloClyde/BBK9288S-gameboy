# gameboy

步步高 **9288S** 上运行的黑白 Game Boy 模拟器。游戏按 160×144 原尺寸显示，下方是触屏手柄。默认每两帧送屏一次，声音可在菜单开启。

![9288S 真机的 ROM 选择界面](docs/media/start.png) ![完整固件 QEMU 运行原创诊断 ROM](docs/media/demo.png)

左图为 9288S 真机，右图为完整固件 QEMU。

## 安装与操作

1. 从本地构建的 `dist/gameboy.exe` 取设备应用，用原机下载工具按「娱乐」分类安装。更新已登记的应用时，使用该应用在 `A:\系统\程序\` 下的原有路径。
2. 把自己准备的 `.gb` ROM 复制到 `A:\` 或其子目录。启动后点上方画面，也可点手柄右上角三横线，再选「选择 ROM」。两处都使用系统文件选择器。
3. 触屏可操作方向、A/B 和 START/SELECT。实体方向键可用，设备的「确定」对应 A，「返回」对应 B。键盘可用 Z/X、空格/退格与 TAB/F1。

先在游戏内存档，再用模拟器菜单的「保存进度」或「保存并退出」写盘。`.SAV` 与 ROM 同名、同目录，`.BAK` 保留上一次保存。支持常见 DMG 卡带和可用黑白模式的双模卡带。

## 构建

在 Windows 上使用 Git、GitHub CLI 和 Python 3.11+。构建需要读取固定的私有 `BBK9288S-sdk` 及其工具链附件。

```powershell
git submodule update --init sdk
python sdk/tools/bootstrap.py
python build.py
python tools/package.py
```

产物是设备用 D300 `gameboy.exe`、安装 ZIP 和 SHA-256 校验文件。ZIP 包含原创 `9288S-demo.gb`。

[构建细节](docs/BUILDING.md) · [验证记录](docs/VALIDATION.md) · [第三方来源和许可](NOTICE.md)
