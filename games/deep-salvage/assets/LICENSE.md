# 资源来源与许可

- 潜艇、海底、珊瑚、沉船、宝物、粒子和界面均由本项目 `src/scene.cpp` 原创程序绘制，无外部图片或模型。
- `music.wav` 由 `tools/gen_assets.py` 原创合成，24 秒单声道 16-bit PCM / 22050 Hz，不使用采样。音效由入口调用运行层合成。
- `deep-font.bin` 由本项目生成脚本调用 `runtime/tools/gen_font.py` 生成，所有中文、拉丁字母、数字与标点均来自工作区公共 `runtime/assets/fonts/GoNotoKurrent-Regular.ttf`，不修改源字体。完整 TTF、`GoNotoKurrent-OFL.txt` 和 `GoNotoKurrent-NOTICE.txt` 随安装包分发。
- 用户提供的 Go Noto Kurrent-Regular 采用 SIL Open Font License 1.1，版权及来源见 [公共字体记录](../../../runtime/assets/fonts/README.md)。本模块原创代码与合成素材没有第三方来源。
