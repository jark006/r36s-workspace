# R36S 运行层

以静态库 `r36s-runtime` 供游戏链接。公共 C++ 接口见 [r36s_runtime.hpp](include/r36s_runtime.hpp)。游戏可用 [r36s::GameLoop](include/r36s_game_loop.hpp) 统一处理输入、固定步长、截图和翻页。共用类型和函数放在 `r36s` 命名空间，例如 `r36s::Font` 和 `r36s::InputDevice::end_frame`。

| 模块 | 约定 |
| --- | --- |
| 输入 | 每帧处理 SDL 事件后调用 `r36s::InputDevice::end_frame`。有动作边沿与持续状态，左摇杆为移动，+x 向右、+y 向下。默认死区 0.18 |
| 游戏菜单 | `GameMenu` 处理标题、暂停、结算及确认弹窗的输入。场景通过 `draw_game_menu` 传入游戏文案与主题色 |
| 时钟与调试 | `r36s::RunOptions` 解析共用运行变量，`r36s::run_delta` 支持固定模拟步长 |
| 显示、2D 与 3D | GLES 2.0，使用 16 位静态索引批处理同一图集上的矩形和字形。先提交 3D，再调用 `r36s::Gfx::begin` 切到窗口绘制 HUD |
| 字体 | 新游戏统一使用公共 Go Noto Kurrent；默认 UI 图集为 `assets/ui/font.bin`。专用图集补齐游戏文案，历史基准图集使用同一解析器 |
| 音频 | SDL 回调混音，最多 16 路。WAV 支持 16-bit PCM 单声道或立体声，加载时转换到设备格式。混音器持有声部所用的 PCM，关闭音频设备后释放 |
| 存档 | 相对路径受 `R36S_SAVE_DIR` 控制，默认以可执行文件目录为基准。使用同目录唯一临时文件、同步写入和重命名。具体文件格式由游戏维护 |

方向键或 WASD 对应移动，Z / Space 确认，X / Backspace 返回，Enter 暂停。掌机退出组合为 Start + Select 或 Start + Fn，键盘为 Esc。

3D 场景可用 `r36s::Render3d::create_target` 在初始化时分配独立的颜色纹理与 16 位深度缓冲。每帧用 `r36s::Render3d::begin_target` 选择目标并清屏、绘制 3D，然后用 `r36s::Gfx::begin` 切回窗口。用 `r36s::Gfx::draw_target` 把场景 RGB 复制到指定区域，随后按窗口坐标绘制 HUD。目标由 `RenderTargetPtr` 持有，在 GL context 销毁前释放。 [星舰突击示例](../games/star-rift/src/scene.cpp)

## 新游戏的 UI 字体

统一字体为 GoNotoKurrent-Regular.ttf，由开发者提供并复制到工作区，采用 SIL OFL 1.1。中文、英文、数字和标点都使用这份字体。`r36s_program` 为 `games/` 下的程序自动复制并打包完整 TTF、OFL 和版权记录。没有专用 `*font.bin` 资源时，自动携带 `assets/ui/font.bin`。 [源字体](assets/fonts/GoNotoKurrent-Regular.ttf)

用 `r36s::Gfx::init(&display, nullptr)` 加载默认 `font.bin`。游戏维护自己的文案时，用生成器的默认字体生成专用图集，通过 `ASSETS` 注册，在初始化时指定其路径。源字体、版本、校验值与许可见公共字体记录。 [公共字体记录](assets/fonts/README.md)

生成器依赖 Pillow，游戏运行不需要额外字体库。默认拉丁字号为 14 px、中文为 16 px，使用隔离环境重新生成公共 UI 图集：

```sh
uv venv build/font-assets/.venv
uv pip install --python build/font-assets/.venv/bin/python Pillow==12.3.0
ui_glyphs=$(python3 - <<'PY'
from pathlib import Path
text = Path("runtime/src/menu.cpp").read_text(encoding="utf-8")
print("".join(sorted({char for char in text
                      if not char.isascii()})))
PY
)
build/font-assets/.venv/bin/python runtime/tools/gen_font.py \
    --out runtime/assets/ui/font.bin --cjk-chars "$ui_glyphs"
```

## 历史图集

`assets/font.bin` 和 `assets/menus/font.bin` 保留历史 DejaVu Sans Mono / Noto Sans CJK SC 图集，分别使用 Bitstream Vera / DejaVu 和 SIL OFL 1.1 许可。水晶猎手和星舰突击仍显式注册菜单图集。复现历史图集时，明确传入源字体；下面的命令更新历史菜单字形：

```sh
glyphs=$(python3 - <<'PY'
from pathlib import Path

sources = [Path("runtime/src/menu.cpp")]
for root in ("games/crystal-run", "games/star-rift"):
    sources.extend((Path(root) / "src").glob("*.cpp"))
print("".join(sorted({char for file in sources for char in file.read_text(encoding="utf-8")
                      if not char.isascii()})))
PY
)
build/font-assets/.venv/bin/python runtime/tools/gen_font.py --out runtime/assets/menus/font.bin \
    --ascii-font /usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf \
    --cjk-font /usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc \
    --cjk-index 2 --cjk-chars "$glyphs"
```

主机自测使用 `ctest --preset host -R '^r36s-runtime$'`，覆盖环境、时钟、字体解析、矩阵与存档。
