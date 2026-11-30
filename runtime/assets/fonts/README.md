# 工作区公共 UI 字体

新游戏统一使用 `GoNotoKurrent-Regular.ttf`（Go Noto Kurrent-Regular）。仓库中的文件是开发者提供的字体原件，大小为 15,515,760 字节，SHA-256 为 `2f2cee5fbb2403df352ca2005247f6c4faa70f3086ebd31b6c62308b5f2f9865`。

字体内嵌名称记录指向 [Go Noto Universal 的 0f4be64 版本](https://github.com/satbyy/go-noto-universal/tree/0f4be64)，版本字符串为 `Version 2.012; ttfautohint (v1.8.4.7-5d5b)`，版权为 `Copyright 2022 The Noto Project Authors`，许可为 SIL Open Font License 1.1。

- `GoNotoKurrent-Regular.ttf`：完整源字体，游戏安装包必须携带。
- `GoNotoKurrent-OFL.txt`：完整 SIL OFL 1.1 文本，取自 Noto 上游 `https://raw.githubusercontent.com/notofonts/noto-fonts/main/LICENSE`。
- `GoNotoKurrent-NOTICE.txt`：本文件的版权、版本、来源及校验记录，随字体分发。

UI 渲染沿用现有 GLES 字形图集，`runtime/tools/gen_font.py` 默认用本字体生成中文、英文、数字和标点。运行时读取对应的 R36F 图集，无需 SDL_ttf，也无需设备安装系统字体。

`r36s_program` 为 `games/` 下的程序自动携带完整 TTF、许可及版权记录。未提供专用 `*font.bin` 图集时，自动附带 `runtime/assets/ui/font.bin`，供 `r36s::Gfx::init(..., nullptr)` 默认加载。专用图集也须由本字体生成，具体中文文案由游戏维护。
