# 工作区公共 UI 字体

游戏统一使用 `font.ttf` 渲染文字，大小为 15,515,760 字节，SHA-256 为 `2f2cee5fbb2403df352ca2005247f6c4faa70f3086ebd31b6c62308b5f2f9865`。

GLES 游戏、月面中继站的 SDL HUD 和文字诊断在运行时读取随包 TTF，用 stb_truetype 按显示字号栅格化字形，结果仅缓存在内存中。设备无需安装系统字体或 SDL_ttf。

`r36s_program` 为游戏和 GLES 诊断自动附带完整 TTF。
