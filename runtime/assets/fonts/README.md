# 系统 UI 字体

运行时调用 `fc-match` 选择覆盖简中和 ASCII 的无衬线字体。当前 R36S 使用 Noto Sans CJK SC Regular。Ubuntu 主机可用 `fontconfig` 和 `fonts-noto-cjk` 提供同一字体。

GLES、SDL 界面和文字诊断共用 stb_truetype，支持具有 TrueType 或 CFF 轮廓的单字体与 TTC 集合。字形按显示字号栅格化并缓存在内存中。

可用 `R36S_FONT_PATH` 指定可信的本地字体，同时用 `R36S_FONT_INDEX` 指定 TTC 字面索引，默认 0。当前 R36S 的 CJK 字体可这样显式选用。

```sh
R36S_FONT_PATH=/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc \
R36S_FONT_INDEX=2 \
build/host/bin/r36s-mountain-post/r36s-mountain-post
```
