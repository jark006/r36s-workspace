# 废铁磁暴 · Scrap Storm

在封闭废车场里驾驶磁铁小车，靠旋转的废铁刀片拆解来袭的机器人。撑到 3 分 30 秒会遇到「废场督工」。击败它即可通关，车体耐久耗尽则当局结束。

| 操作 | R36S | 键盘 |
| --- | --- | --- |
| 移动、选择菜单 | 左摇杆或十字键 | WASD 或方向键 |
| 释放磁暴、确认 | A | Z 或 Space |
| 返回 | B | X 或 Backspace |
| 暂停、继续 | Start | Enter |
| 退出 | Start + Select 或 Start + Fn | Esc |

靠近敌机留下的废铁即可吸取。累计废铁增加刀片数量，最多八片，后四片组成外圈。按 A 释放磁暴，对附近敌人造成伤害和击退，同时清除范围内的弹丸。吸取废铁也会缩短剩余充能时间。

升级时战斗暂停，从随机出现的零件中选一件。刀口和转子提高绕车武器的输出，线圈和电容强化拾取与磁暴，履带和底盘提供移速与耐久。车体受损时有机会选到应急维修。冲撞机在冲锋前会标出方向，炮台机会提前瞄准。督工轮流向前方和四周开火，耐久减半后加快攻击。

最高分保存在 `r36s-scrap-storm.sav`。固定帧、自动游玩和调试场景沿用运行层的存档隔离。

## 构建与调试

在工作区根目录执行。

```sh
tools/r36s build host scrap-storm
build/host/bin/r36s-scrap-storm/r36s-scrap-storm
build/host/bin/r36s-scrap-storm/r36s-scrap-storm --self-test
tools/r36s smoke scrap-storm --state boss --frames 8 --audio
tools/r36s package scrap-storm
```

使用 GNU C++23、SDL2 和 GLES 2.0。调试场景支持 `title`、`help`、`play`、`pause`、`upgrade`、`boss`、`over` 和 `win`。不指定场景时，`tools/r36s smoke` 启用自动游玩。程序自测包含一整局自动通关。

战场、磁车、机器人和特效均由游戏代码绘制。背景音乐是本项目合成的原创循环，音效由运行层实时合成。字体图集由公共 Go Noto Kurrent 字体生成，安装包带有完整源字体、SIL OFL 许可和版权记录。重新生成图集和音乐时，使用安装了 Pillow 的 Python 环境运行 `python3 games/scrap-storm/tools/gen_assets.py`。

[调试参数](../../docs/development.md) · [真机与 Ports](../../docs/device.md) · [字体与许可](../../runtime/assets/fonts/README.md)

## 验收记录

2026-12-01 通过主机图形检查、AddressSanitizer、UndefinedBehaviorSanitizer 和 AArch64 安装布局检查。R36S 上从已安装的 Ports 启动器以固定步长自动游玩，216.94 秒游戏时间击败督工，得分 6775，并输出 640×480 胜利画面。ALSA 音频和背景音乐成功启动。实体操控、外放听感和从 EmulationStation 手动进入游戏仍待现场验证。
