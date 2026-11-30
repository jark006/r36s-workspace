# R36S 工作区协作指南

## 职责

开发者提供应用需求、游戏创意、项目方向和体验反馈。Agent 对实现承担端到端责任，包括目录与架构、引擎和工具、素材生产、调试、性能、设备发布和文档。根据反馈落实可运行的结果，自行决定可逆的工程细节。交付时说明影响使用或玩法的假设、设备结果和实际验收缺口。

默认使用简体中文。开始工作时先读 [README.md](README.md) 和任务涉及的模块说明。存在 `.codegraph/` 时优先用 CodeGraph 定位源码和调用关系，否则使用 `rg`。工具链和生成目录按需读取明确的文件。

## 工程边界

- 在根目录构建。应用和实用工具放 `apps/<name>/`，游戏放 `games/<name>/`，测试和设备探针放 `diagnostics/`。项目通过 `r36s_program` 注册。
- 完成的游戏、可玩的 Demo 和实用应用通过 `r36s_program(... PORTS ...)` 发布到 Ports。测试和探针的设备包放 `/home/ark/r36s-debug/` 或临时目录，直接从包内启动。
- 采用 GNU C++23（`-std=gnu++23`），构建默认启用 `-Wall -Wextra -Wpedantic -Werror`。游戏按入口、状态与逻辑、场景绘制组织。共用代码放在 `runtime/`。主机和掌机沿用 SDL2 输入，目标图形以 640×480 和 GLES 2.0 为基线。
- 项目自有 C++ 代码用 RAII 管理资源，以引用表达必需对象，以 `std::span` 和 `std::string_view` 表达借用的缓冲区和文本。有明确外部格式的文件按字段编码。
- 游戏提供 `--self-test`、固定帧、截图和自动游玩，测试与调试入口隔离写存档。新增机制时优先直接验证状态变化、资源或交互。平台功能的验收覆盖实际设备路径。
- 资源和生成方法放在所属模块，记录来源和许可。构建、截图、私有配置、工具链与存档放入忽略目录。保留已有工作区产物和设备存档。
- 新游戏的所有 UI 文字统一使用 `runtime/assets/fonts/GoNotoKurrent-Regular.ttf`，安装包携带完整原字体及其 OFL/版权记录。`r36s_program` 自动附带这些公共资源；默认图集为 `runtime/assets/ui/font.bin`，专用字形图集用 `runtime/tools/gen_font.py` 的默认字体生成并补齐游戏文案。详见 [公共字体记录](runtime/assets/fonts/README.md)。

## 工作流程

1. 主机先跑相关自测与截图，必要时跑 AddressSanitizer / UndefinedBehaviorSanitizer。
2. 涉及目标编译、平台或发布时运行 `tools/r36s check r36s`，真实硬件行为用真机验证。
3. 设备优先用 RemoteOps。首次使用 RemoteOps 前，必须先调用一次 `remote-ops.set_remote`，传入 `ip="192.168.43.201"` 和 `port=8022`。先做只读检查，再在设备临时目录运行包内测试。可发布项目通过包内测试后，按部署手册验证 Ports 安装，保留上一版本和菜单元数据。
4. 汇报已执行的检查、结果和未覆盖的条件。设备或依赖异常时记录具体错误，继续独立可验证的部分。

## 本机环境

默认在 WSL ext4 工作，下载和解压放在工作区或 Linux home。需要 WSL sudo 或 Windows 管理员权限的操作交给开发者。访问 Windows 前按任务阅读本机的 Windows 与 WSL 交互参考 `~/.codex/windows-wsl.md`。GitHub 使用 SSH。主机工具只依赖 Python 标准库，需要安装额外 Python 依赖时用 `uv venv`。
