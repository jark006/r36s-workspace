# 开发与调试

在工作区根目录使用 `tools/r36s`。CMake 维护程序注册和资源清单。开发时可以只构建相关程序。公共组件变更时跑完整验收。

## VS Code 与 IntelliSense

通过 VS Code 的 WSL 窗口打开工作区，在 WSL 中安装 `.vscode/extensions.json` 推荐的 C/C++ 和 CMake Tools 扩展。IntelliSense 从 CMake 的编译数据库读取每个源文件的真实编译参数，包括 GNU C++23、SDL2 头文件、第三方依赖和平台宏。

首次配置或新增源文件后运行：

```sh
cmake --preset host
# 掌机配置需要 tools/r36s bootstrap 提供工具链
cmake --preset r36s
```

两个配置分别生成 `build/host/compile_commands.json` 和 `build/r36s/compile_commands.json`，后续配置、构建时自动更新。工作区根目录的 `compile_commands.json` 是指向主机数据库的相对符号链接；数据库和此链接均为忽略的本机生成产物，不提交绝对路径到 Git。

默认 IntelliSense 配置为 `WSL Host`。开发掌机专用路径时，从命令面板执行 `C/C++: Select IntelliSense Configuration`，选择 `R36S AArch64`。编译数据库不含当前文件时，编辑器使用对应的编译器、GNU C++23 和基础头文件路径作为回退；可选模块需要先在 CMake 中启用，才能获得其完整编译命令。

`Ctrl+Shift+B` 运行 `R36S: Build Host`。命令面板的 `Tasks: Run Task` 还提供主机检查、主机配置、AArch64 配置和 AArch64 构建，沿用工作区现有脚本与 presets。

| 命令 | 覆盖 |
| --- | --- |
| `tools/r36s check host` | 原生构建、CTest、安装器逻辑 |
| `tools/r36s check host --render` | 加测 640×480 图形输出（含 GLES 场景与字体）和 dummy 音频 |
| `tools/r36s check asan` | 地址和未定义行为检查 |
| `tools/r36s check r36s` | 交叉构建、安装布局、ELF64、AArch64、解释器、依赖和 RPATH |
| `tools/r36s check all` | 主机、Sanitizer 和目标三个配置 |
| `tools/r36s smoke star-rift --state fx --frames 12` | 单个游戏场景截图 |
| `tools/r36s smoke crystal-run --frames 300 --audio` | 自动游玩与主机 dummy 音频 |

## 增加实用工具、应用或诊断程序

应用放 `apps/<slug>/`，测试和设备探针放 `diagnostics/<slug>/`。用 `r36s_program` 注册目标和资源，并在根 CMake 添加子目录。`MODE` 按运行方式选择 `software`、`gles` 或 `audio`。准备发布的实用应用、成品游戏和可玩 Demo 加上 `PORTS`。测试和探针打包后可在掌机调试目录验证和运行。 [按键检测](../apps/button-check/) · [设备部署手册](device.md)

## 增加或迭代游戏

1. 在 `games/<slug>/` 实现玩法。2D 场景可参考水晶猎手，有深度相机的场景可参考星舰突击。 [水晶猎手](../games/crystal-run/) · [星舰突击](../games/star-rift/)
2. 用 `r36s_program(r36s-<slug> TITLE "..." MODE gles SOURCES ... LIBRARIES r36s-runtime ASSETS ...)` 注册程序，并从根 CMake 添加目录。构建输出旁会复制资源，打包使用同一份文件列表。新游戏统一使用 Go Noto Kurrent 字体，构建自动携带完整 TTF 与许可，未指定专用 `*font.bin` 时附带公共 UI 图集。专用图集由 `runtime/tools/gen_font.py` 的默认字体生成，补齐游戏文案后通过 `ASSETS` 注册。 [公共字体](../runtime/assets/fonts/README.md)
3. 用下表中的文件划分职责。通过 `r36s::GameLoop::run` 每帧处理输入、推进规则、处理事件并绘制。支持自动游玩和调试场景，便于从正式入口验证画面。
4. 运行主机自测和图形验收，检查 HUD、文字、实体和边界。接着执行 [设备验证](device.md)。

| 文件 | 职责 |
| --- | --- |
| `main.cpp` | 初始化设备、读取配置和最高分、运行帧循环。收到玩法事件后播放音效，结算时保存新纪录。 |
| `game.hpp`、`game.cpp` | 持有当局状态，根据输入和步长更新玩法并返回本帧事件。随机种子由状态或入口提供，逻辑自测直接调用 `game_update`。 |
| `scene.cpp` | 读取游戏状态并绘制。3D 场景还持有网格、离屏目标等图形资源。 |

主菜单、暂停和结算可使用 `r36s::GameMenu`。它将方向键、摇杆和确认键解释成开始、继续、返回主菜单或退出指令。游戏解释指令并决定如何开始新一局。场景提供标题、玩法说明、结算摘要和主题色，再用 `draw_game_menu` 绘制。水晶猎手展示 2D 碰撞和受击反馈，星舰突击展示 3D 资源生命周期和同帧多个事件。 [水晶猎手](../games/crystal-run/src/game.cpp) · [星舰突击](../games/star-rift/src/scene.cpp)

## 运行参数

图形程序支持 `R36S_FRAMES` 与 `R36S_SCREENSHOT`。游戏还支持以下设置。专用设置见各项目 README。

| 变量 | 含义 |
| --- | --- |
| `R36S_FRAMES` | 画指定帧数后退出，默认 0 |
| `R36S_SCREENSHOT` | 固定帧运行的最后一帧输出为 BMP |
| `R36S_AUTOPLAY` | `1` 启用自动游玩 |
| `R36S_AUDIO` | `0` 静音 |
| `R36S_FIXED_DELTA_MS` | 1–250 毫秒的固定模拟步长，默认 0 使用真实时间 |
| `R36S_DEBUG_STATE` | 游戏场景，如 `title`、`play`、`pause` 或 `over` |
| `R36S_SAVE_DIR` | 存档目录，由调用者创建。相对存档名默认以可执行目录为基准 |
| `R36S_FONT_PATH` | 游戏运行层字体路径 |

固定帧、自动游玩和调试场景关闭正式存档写入。可以用 `--self-test` 从包内直接运行无窗口测试。主机 GLES 调试使用 `offscreen`，SDL 软件输出使用 `dummy`。通过 SDL 环境变量手动选择窗口环境或设备后端时，直接运行目标可执行文件。

在有窗口的主机上可以用 `gdb --args build/host/bin/r36s-crystal-run/r36s-crystal-run` 调试。把长时间复现缩短到固定场景和帧数，再在实机用 KMSDRM 验证。
