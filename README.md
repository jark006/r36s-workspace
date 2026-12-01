# R36S 应用与游戏开发工作区

面向 R36S 掌机的原生 SDL2、OpenGL ES 和 Vulkan 开发工作区，涵盖实用工具、通用应用、游戏和设备诊断。开发者提供项目方向、功能需求和体验反馈。AI Agent 负责技术决策、实现、调试、共用组件、设备验证与交付。

| 目录 | 内容 |
| --- | --- |
| [apps/](apps/) | 实用工具与通用应用，包括[按键检测](apps/button-check/) |
| [games/](games/) | [水晶猎手](games/crystal-run/)、[星舰突击](games/star-rift/)、[深海打捞](games/deep-salvage/)、[废铁磁暴](games/scrap-storm/)、[山间邮局](games/mountain-post/)、[山海修理铺](games/coast-workshop/)和 Vulkan 3D 演示游戏 [月面中继站](games/lunar-relay/) |
| [runtime/](runtime/) | 输入、图形、字体、音频、时钟、调试参数和存档 |
| [diagnostics/](diagnostics/) | [GLES 场景、字体与性能](diagnostics/gles/)、[Vulkan](diagnostics/vulkan/)、[音频](diagnostics/audio/)和[多媒体](diagnostics/media/)诊断 |
| [platform/r36s/](platform/r36s/) | AArch64 工具链配置、目标 SDL2 链接文件和启动器模板 |
| [tools/](tools/) | 构建、截图、打包和设备安装 |
| [third_party/](third_party/) | 按需构建的第三方开发库和多媒体探针依赖 |

## 在工作区根目录运行

主机需要 CMake 3.21+、Ninja、GCC 13+ 的 C++ 编译器、Python 3.11+ 和 SDL2 开发包。图形自测需要 Mesa EGL 或可用的系统 EGL。系统字体由 Fontconfig 选取。交叉构建另需 `curl`、`tar`、XZ 和 `readelf`。Ubuntu 的常用依赖为 `cmake ninja-build build-essential g++ python3 libsdl2-dev libegl-mesa0 libgl1-mesa-dri fontconfig fonts-noto-cjk curl xz-utils binutils`。

```sh
tools/r36s list
tools/r36s build host crystal-run
./build/host/bin/r36s-crystal-run/r36s-crystal-run
tools/r36s check host --render
tools/r36s check asan
tools/r36s bootstrap
tools/r36s check r36s
tools/r36s package crystal-run button-check
```

截图放在 `build/host/captures/`，掌机安装包放在 `build/packages/`，设备测试输出放在 `build/device/`。工具命令接受省略 `r36s-` 的短名。可直接使用 `cmake --preset host`、`cmake --build --preset host` 和 `ctest --preset host`。

- OpenCV Mobile、stb、GLM、cgltf、pl_mpeg、Eigen 和 Abseil 的启用方式见 [第三方库](third_party/README.md)。
- 应用与游戏开发、调试入口和验收见 [开发指南](docs/development.md)。
- 成品游戏、可玩 Demo 和实用应用可安装到 Ports。测试和探针在设备调试目录运行。 [部署手册](docs/device.md)
- 掌机输入、显示和性能实测见 [平台记录](docs/hardware.md)。
- 游戏与应用在运行时使用系统字体。 [字体说明](runtime/assets/fonts/README.md)
- Agent 的工作范围和约束见 [AGENTS.md](AGENTS.md)。
