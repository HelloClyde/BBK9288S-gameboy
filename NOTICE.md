# 来源和许可

新增模拟器前端、测试、项目工具和原创素材采用 [MIT 许可](LICENSE)。

- GB 内核使用 [Peanut-GB](https://github.com/deltabeard/Peanut-GB)。上游提交、文件散列和移植范围见 [upstream.json](upstream.json)。内核保留 MIT 许可及 Mahyar Koshkouei、SameBoy 和 Lior Halphon 的原始声明。
- 固定的 `BBK9288S-sdk` 维护在独立仓库。构建时使用 [应用补丁](tools/sdk-9288s.patch) 接入音频服务和应用专用图标、头文件目录。补丁基于 SDK 源码，沿用 SDK 的 Apache-2.0 许可。原厂头文件、Apmk 和工具链分别适用 SDK 的许可与来源说明。
- `src/ui_font.h` 的当前字模由 Windows 宋体栅格化而来，许可范围尚待核实。当前私有快照以这些字模复现已测版本。公开分发前可换成可再分发字库并重新生成字模。
- `assets/9288S-demo.gb`、启动图标和生成逻辑为本项目原创。商业 ROM、Nintendo 启动 ROM、固件、NAND 和设备存档均在各自来源处保管。
- 上游回归需要的第三方测试 ROM 由开发者另行取得。依赖与提交见 [构建说明](docs/BUILDING.md)。
