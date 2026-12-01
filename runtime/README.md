# R36S 运行层

以静态库 `r36s-runtime` 供游戏链接。公共 C++ 接口见 [r36s_runtime.hpp](include/r36s_runtime.hpp)。游戏可用 [r36s::GameLoop](include/r36s_game_loop.hpp) 统一处理输入、固定步长、截图和翻页。共用类型和函数放在 `r36s` 命名空间，例如 `r36s::Font` 和 `r36s::InputDevice::end_frame`。

| 模块 | 约定 |
| --- | --- |
| 输入 | 每帧处理 SDL 事件后调用 `r36s::InputDevice::end_frame`。有动作边沿与持续状态，左摇杆为移动，+x 向右、+y 向下。默认死区 0.18 |
| 游戏菜单 | `GameMenu` 处理标题、暂停、结算及确认弹窗的输入。场景通过 `draw_game_menu` 传入游戏文案与主题色 |
| 时钟与调试 | `r36s::RunOptions` 解析共用运行变量，`r36s::run_delta` 支持固定模拟步长 |
| 显示、2D 与 3D | GLES 2.0，使用 16 位静态索引批处理同一图集上的矩形和字形。先提交 3D，再调用 `r36s::Gfx::begin` 切到窗口绘制 HUD |
| 字体 | 运行时读取随包的 Go Noto Kurrent TTF，按显示字号栅格化并缓存字形 |
| 音频 | SDL 回调混音，最多 16 路。WAV 支持 16-bit PCM 单声道或立体声，加载时转换到设备格式。混音器持有声部所用的 PCM，关闭音频设备后释放 |
| 存档 | 相对路径受 `R36S_SAVE_DIR` 控制，默认以可执行文件目录为基准。使用同目录唯一临时文件、同步写入和重命名。具体文件格式由游戏维护 |

方向键或 WASD 对应移动，Z / Space 确认，X / Backspace 返回，Enter 暂停。掌机退出组合为 Start + Select 或 Start + Fn，键盘为 Esc。

3D 场景可用 `r36s::Render3d::create_target` 在初始化时分配独立的颜色纹理与 16 位深度缓冲。每帧用 `r36s::Render3d::begin_target` 选择目标并清屏、绘制 3D，然后用 `r36s::Gfx::begin` 切回窗口。用 `r36s::Gfx::draw_target` 把场景 RGB 复制到指定区域，随后按窗口坐标绘制 HUD。目标由 `RenderTargetPtr` 持有，在 GL context 销毁前释放。 [星舰突击示例](../games/star-rift/src/scene.cpp)

## 新游戏的 UI 字体

统一字体为 `GoNotoKurrent-Regular.ttf`。`r36s_program` 为游戏和 GLES 诊断打包完整 TTF、OFL 和版权记录。 [公共字体](assets/fonts/README.md)

`r36s::Gfx::init(&display, nullptr)` 加载可执行文件旁的 TTF。`gfx.text` 的缩放参数乘以基础字号后取整，运行时按该像素字号生成并缓存字形。月面中继站的 SDL HUD 共用同一字形缓存实现。主机自测覆盖中英文、不同字号与缓存复用。
