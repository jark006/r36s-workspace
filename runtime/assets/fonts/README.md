# 工作区公共 UI 字体

新游戏统一使用 `GoNotoKurrent-Regular.ttf`（Go Noto Kurrent-Regular）。仓库中的文件是开发者提供的字体原件，大小为 15,515,760 字节，SHA-256 为 `2f2cee5fbb2403df352ca2005247f6c4faa70f3086ebd31b6c62308b5f2f9865`。

字体内嵌名称记录指向 [Go Noto Universal 的 0f4be64 版本](https://github.com/satbyy/go-noto-universal/tree/0f4be64)，版本字符串为 `Version 2.012; ttfautohint (v1.8.4.7-5d5b)`，版权为 `Copyright 2022 The Noto Project Authors`，许可为 SIL Open Font License 1.1。

- `GoNotoKurrent-Regular.ttf`：完整源字体，游戏安装包必须携带。
- `GoNotoKurrent-OFL.txt`：完整 SIL OFL 1.1 文本，取自 Noto 上游 `https://raw.githubusercontent.com/notofonts/noto-fonts/main/LICENSE`。
- `GoNotoKurrent-NOTICE.txt`：本文件的版权、版本、来源及校验记录，随字体分发。

GLES 游戏、月面中继站的 SDL HUD 和文字诊断在运行时读取随包 TTF，用 stb_truetype 按显示字号栅格化字形，结果仅缓存在内存中。设备无需安装系统字体或 SDL_ttf。

`r36s_program` 为游戏和 GLES 诊断自动附带完整 TTF、许可及版权记录。
