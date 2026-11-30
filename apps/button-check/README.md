# 按键检测

从 Ports 选择「按键检测」，即可查看当前手柄、按键状态、摇杆轴读数和最近的输入事件。按住 Start + Select 或 Start + Fn 退出。原始按钮编号见 [平台记录](../../docs/hardware.md)。

主机运行 `tools/r36s build host button-check` 后，启动 `build/host/bin/r36s-button-check/r36s-button-check`，按 Esc 退出。键盘模拟映射为 Z/X/S/A 对应 B/A/X/Y，方向键模拟十字键，Q/W/1/2 模拟肩键，Backspace/Enter/Tab 模拟 Select/Start/Fn，C/V 模拟两个摇杆按键，F/H/T/G 与 J/L/I/K 模拟左、右摇杆。

从根目录运行 `tools/r36s smoke button-check` 生成固定帧截图，运行 `tools/r36s package button-check` 生成掌机包。 [真机验证与安装](../../docs/device.md)
