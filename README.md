# gameboy

步步高 **9288S** 上运行的黑白 Game Boy 模拟器。游戏按 160×144 原尺寸显示，下方是触屏手柄。默认每两帧送屏一次，声音可在菜单开启。

![9288S 真机的 ROM 选择界面](docs/media/start.png) ![完整固件 QEMU 运行原创诊断 ROM](docs/media/demo.png)

左图为 9288S 真机，右图为完整固件 QEMU。

## 安装与操作

1. 从 [GitHub Releases](https://github.com/HelloClyde/BBK9288S-gameboy/releases) 下载安装包，也可使用本地构建的 `dist/gameboy.exe`。用原机下载工具按「娱乐」分类安装。更新已登记的应用时，使用该应用在 `A:\系统\程序\` 下的原有路径。
2. 把自己准备的 `.gb` ROM 复制到 `A:\` 或其子目录。启动后点上方画面，也可点手柄右上角三横线，再选「选择 ROM」。两处都使用系统文件选择器。
3. 机身方向键移动，「确定」对应 A，「退出」对应 B。可以按住方向键再按 A 或 B。触屏手柄也可操作方向和 A/B，底部是 START 和 SELECT。游戏中点手柄右上角的三横线可暂停并打开菜单。

暂停菜单的「保存快照」记录当前画面和游戏状态。「恢复快照」会从该位置继续运行，重启应用后加载同一个 ROM 也可恢复。每个 ROM 有一个快照槽，再次保存会更新该槽。两个轮换写入的快照文件位于 ROM 同目录，文件名以 `.STA` 和 `.STB` 结尾。

「退出游戏」会照常写入游戏内存档。`.SAV` 与 ROM 同名、同目录，`.BAK` 保留上一份存档。恢复快照也会恢复当时的卡带存档区，再退出时会按恢复后的状态写盘。支持常见 DMG 卡带和可用黑白模式的双模卡带。

## 9288S 真机游戏测试

测试采用跳帧 1。逻辑 FPS 是模拟器每秒完成的 GB 帧数，显示 FPS 是每秒提交给屏幕的游戏帧数。

| 游戏与场景 | 真机截图 | 关声<br>逻辑 FPS | 关声<br>显示 FPS | 开声<br>逻辑 FPS | 开声<br>显示 FPS |
| --- | :---: | ---: | ---: | ---: | ---: |
| 口袋妖怪红<br>标题菜单 | <img src="docs/media/benchmarks/pokemon-red.png" width="160" alt="口袋妖怪红真机截图"> | 60.15 | 29.83 | 59.82 | 29.96 |
| Tobu Tobu Girl<br>Plains | <img src="docs/media/benchmarks/tobu-tobu-girl.png" width="160" alt="Tobu Tobu Girl 真机截图"> | 60.43 | 30.45 | 59.48 | 29.71 |
| 俄罗斯方块<br>A 型 0 级 | <img src="docs/media/benchmarks/tetris.png" width="160" alt="俄罗斯方块真机截图"> | 58.64 | 29.31 | 59.73 | 29.77 |
| 超级马力欧大陆<br>游戏画面 | <img src="docs/media/benchmarks/super-mario-land.png" width="160" alt="超级马力欧大陆真机截图"> | 59.39 | 29.80 | 59.71 | 29.94 |
| 星之卡比<br>Green Greens | <img src="docs/media/benchmarks/kirbys-dream-land.png" width="160" alt="星之卡比真机截图"> | 59.57 | 29.66 | 56.81 | 28.45 |
| 马力欧医生<br>单人 0 级 | <img src="docs/media/benchmarks/dr-mario.png" width="160" alt="马力欧医生真机截图"> | — | — | 60.04 | 30.05 |
| 恶魔城 II<br>水晶城 | <img src="docs/media/benchmarks/castlevania-ii.png" width="160" alt="恶魔城 II 真机截图"> | 59.99 | 29.94 | 59.78 | 29.81 |
| 银河战士 II<br>SR388 着陆区 | <img src="docs/media/benchmarks/metroid-ii.png" width="160" alt="银河战士 II 真机截图"> | — | — | 59.68 | 29.85 |
| 塞尔达传说 梦见岛<br>梅贝村室外 | <img src="docs/media/benchmarks/links-awakening.png" width="160" alt="塞尔达传说 梦见岛真机截图"> | 53.85 | 26.77 | 59.86 | 29.94 |
| GB Wordle<br>猜词盘面 | <img src="docs/media/benchmarks/gb-wordle.png" width="160" alt="GB Wordle 真机截图"> | 34.63 | 17.31 | — | — |

部分游戏的关声和开声数据来自不同阶段的构建。`—` 表示该设置暂无实测数据。[测试版本与采样时长](docs/VALIDATION.md#游戏帧率记录)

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
