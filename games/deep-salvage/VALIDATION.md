# 深海打捞验收记录

## Go Noto Kurrent UI 更新 · 2026-12-01

已将用户提供的 `GoNotoKurrent-Regular.ttf` 原样复制到 `runtime/assets/fonts/`。所有 UI 中文、英文、数字和标点由该字体栅格化为 `deep-font.bin`；完整 TTF、OFL 1.1 和版权记录随游戏分发。工作区新游戏默认图集和构建打包流程也已接入该字体，并在 AGENTS.md 记录统一要求。

- 源字体 SHA-256 为 `2f2cee5fbb2403df352ca2005247f6c4faa70f3086ebd31b6c62308b5f2f9865`，本机副本、安装包和正式 Ports 版本的完整 TTF 均与用户源文件一致。
- 深海打捞专用图集为 330 个字形、256×413。检查公共 UI 图集和专用图集的字符均有源字体覆盖，并核对代表性中英文、数字和标点的像素与该 TTF 栅格化结果一致。
- `tools/r36s check host --render` 通过，涵盖 CTest、5 个安装器测试和图形及音频检查。另检查深海打捞标题、整备、指南、潜航、低氧、暂停、结算和完成界面。
- `tools/r36s check r36s` 通过，确认游戏安装布局包含完整字体与许可文件。
- 设备临时包通过哈希校验、43 项自测、标题/指南/带 ALSA 音频潜航截图；正式 Ports 根启动器完成标题截图与 1,000 帧自动航程，三件遗物全部回收。
- 更新前记录的 13 个其他启动器及存档 SHA-256 保持一致，包含用户正在使用的 44 字节深海打捞存档。菜单文件逐字节未变，上一版本及原启动器备份均保留。

正式 Ports 启动器位于 `/roms/ports/r36s-deep-salvage.sh`。使用 `tools/r36s package deep-salvage` 可从源码生成 `build/packages/r36s-deep-salvage.tar.gz`。 [设备部署手册](../../docs/device.md)

字体更新通过验收时，设备正式版本位于 `/roms/ports/r36s-deep-salvage/.releases/fa3750d011d45141441ae21fc1ee1f81edbaa5ac07d37b940e7d72a3a33e1636/`，原启动器备份位于 `/roms/ports/r36s-deep-salvage/.backups/install-0or94kch/r36s-deep-salvage.sh`。

## 玩法与 Ports 验收 · 2026-12-01

本轮验证早于上述字体更新。

### 结果

主机与 R36S 均通过无窗口自测。游戏已安装到正式 `/roms/ports/r36s-deep-salvage.sh`，菜单登记为「深海打捞 · Deep Salvage」。刷新 EmulationStation 游戏列表后可在 Ports 中选择。最终正式启动器完成标题、带音频潜航和 1,000 帧自动航程截图。

### 已执行检查

| 检查 | 结果 |
| --- | --- |
| `tools/r36s check host` | 11 个 CTest 全部通过，安装器 5 个 Python 测试通过 |
| 深海打捞 `--self-test` | 43 项通过；自动驾驶 1,640 个 50 ms 模拟步完成三趟潜航，遗物掩码为 7 |
| 主机图形 | 标题、整备、指南、潜航、沉船、深渊、低氧、暂停、结算、完成与声呐特效均输出 640×480 截图，人工检查布局与中文字形 |
| 主机音频 | 300 帧自动游玩使用 SDL dummy 音频，成功加载原创背景 WAV |
| `tools/r36s check asan` | 11 个 CTest 全部通过，AddressSanitizer 与 UndefinedBehaviorSanitizer 未报告错误 |
| 最终源码复验 | 清理未使用状态字段后，重新构建主机、ASan 和目标，深海打捞主机与 ASan CTest 再次通过 |
| `tools/r36s check r36s` | AArch64 ELF64、解释器、依赖、RPATH 与安装布局检查通过 |
| 主机实际入口自动航程 | 1,000 帧、100 ms 固定步长完成三件遗物；预置测试存档逐字节未变 |
| 设备临时包 | 哈希验证、自测、标题、潜航、暂停、沉船截图通过；潜航 180 帧成功打开实际 ALSA 并加载音乐 |
| 设备 Ports 演练 | 在实际 exFAT Ports 挂载内安装与重复安装通过；保留预置测试存档，菜单仅登记一条记录；演练目录已清理 |
| 正式 Ports 安装 | 包内自测、暂存启动器与正式根启动器截图均通过，菜单登记成功 |
| 正式启动器复验 | 标题 8 帧、实际音频潜航 180 帧、自动航程 1,000 帧全部通过；三趟潜航取得全部三件遗物，并继续普通打捞 |
| 已有数据保留 | 安装前记录的 12 个已有启动器与存档 SHA-256 保持一致；删除本次新增的 XML 条目后，菜单与安装前原始字节完全一致；调试没有创建正式游戏存档 |

设备为 `192.168.43.201:8022` 的 DarkOSRE / Debian 13、Linux 4.4.189、AArch64、Mali-G31，实际显示走 SDL KMSDRM + `libEGL.so`，分辨率 640×480。已检查潜航截图的 HUD 记录约 60 FPS。主机截图使用 Mesa offscreen。

### 实际验收缺口

已验证 RemoteOps 启动、实际图形、音频设备打开与加载、真实 Ports 根启动器及自动游玩。尚未手工验收实体按键手感、扬声器听感、从 EmulationStation 点选后返回的体验和长时间连续人工游玩。首版玩法采用固定地图，返航建议为带余量的估算，绕路与海流仍需要玩家判断。
