# 深海打捞 · Deep Salvage

驾驶小潜艇「小灯笼」寻找海底宝物，管理氧气和载重，把货物带回母船出售并升级装备。回收铜制航海钟、失落星盘和深海信标，逐步解锁珊瑚浅礁、静默沉船、蓝色深渊；三件遗物全部回收后可以继续自由打捞。

## 游玩

从标题进入母船整备，选择海域或购买装备，然后出航。靠近宝物按 A 打捞。白色母船标记始终显示在雷达上，左上方向指示器指向返航方向。回到母船的环形停靠区按 A 结算：只有带回港口的货物才会变成资金，遗物也只有成功返港才会解锁海域。

载重从空舱到满舱会使巡航速度降低最多 48%，惯性需要预留刹车距离。声呐消耗 2 秒氧气，冷却 6 秒，在附近画面与整张雷达上标记宝物。推进加速为 1.75 倍速度，每秒额外消耗 1.15 秒氧气。B 抛出最后装入的一件货物减重，可以原地重新打捞。绿色氧气瓶可补充 28 秒氧气，不占货舱。

水母和掠食鱼会损坏船体，高速撞礁或沉船钢板也会受伤。船体耗尽、氧气耗尽或确认放弃潜航时，由救援船接回，丢失本趟货物，已有资金和升级保留。整备与暂停不消耗氧气；整备免费补满氧气并修复船体。

| 操作 | R36S | 键盘 |
| --- | --- | --- |
| 驾驶、选择菜单 | 十字键 / 左摇杆 | 方向键 / WASD |
| 打捞、靠港、确认 | A | Z / Space |
| 抛出最后一件货物、返回 | B | X / Backspace |
| 声呐 | L1 | Q |
| 按住加速 | R1 | E |
| 暂停 / 继续 | Start | Enter |
| 退出 | Start + Select / Start + Fn | Esc |

海域行可用十字键左右切换，摇杆负责上下选择。未解锁的海域会提示先回收上一海域遗物。暂停菜单提供指南和放弃潜航，放弃需要确认。

## 内容与数值

| 装备 | 初始值 | 每级变化 | 三级升级费用 |
| --- | --- | --- | --- |
| 氧气舱 | 110 秒 | +30 秒 | 90 / 180 / 300 |
| 货舱 | 12 单位 | +6 单位 | 80 / 160 / 280 |
| 推进器 | 112 像素/秒 | +19 像素/秒 | 100 / 190 / 320 |

三片海域的海底分别位于世界坐标 1020、1260、1500；HUD 每 4 像素折合 1 米。机械零件、珍珠、货箱分别重 2、1、4 单位，每片海域提供更高售价。遗物重 5 单位，售价分别为 220、360、500。海域越深，氧气基础消耗越高，危险生物数量越多。中层横向海流会影响航向。

首版采用固定地形和宝物位置，危险生物相位由确定性随机数产生。重访海域补充普通宝物，已带回的遗物换为货箱；无需刷取遗物即可赚取升级资金。返航建议根据横纵距离、当前载重航速、海域消耗和绕路余量估算，不能保证绕礁后仍有足够氧气。

## 构建与验收

在工作区根目录运行：

```sh
tools/r36s build host deep-salvage
build/host/bin/r36s-deep-salvage/r36s-deep-salvage --self-test
tools/r36s smoke deep-salvage --state play --frames 8
tools/r36s smoke deep-salvage --state harbor
tools/r36s smoke deep-salvage --state wreck
tools/r36s smoke deep-salvage --frames 300 --audio
tools/r36s check asan
tools/r36s check r36s
tools/r36s package deep-salvage
```

`--self-test` 不开窗口，直接检查拾取、载重、抛货、结算、升级、声呐、暂停、氧气与船体失败、地图可达位置、碰撞子步、存档校验和自动游玩完成全部遗物。自动驾驶用小网格避开真实碰撞体，不传送潜艇或修改氧气。

支持共用 `R36S_FRAMES`、`R36S_SCREENSHOT`、`R36S_FIXED_DELTA_MS`、`R36S_AUTOPLAY`、`R36S_AUDIO`、`R36S_SAVE_DIR`、`R36S_FONT_PATH`。`R36S_DEBUG_STATE` 支持 `title`、`harbor`、`help`、`play`、`pause`、`over`、`low`、`wreck`、`abyss`、`won`、`fx`、`sfx`。`R36S_DEEP_SALVAGE_MUSIC` 可指定背景 WAV。

固定帧、自动游玩和调试场景从独立空白档案开始，不读取或写入正式存档。正常游玩在升级或潜航结算后原子保存 `r36s-deep-salvage.sav`，记录资金、三级装备、遗物进度、潜航次数、单趟纪录和累计收益。格式为 `DSAL`、little-endian v1、8 个 u32 字段和 FNV-1a 校验，共 44 字节。无效、截断或多余字节的存档不会被当成有效档案。未完成的潜航不保存货物。

## 实现与素材

C++23 + SDL2 + GLES 2.0，640×480。逻辑与绘制分离，2D 矩形和中文字形由运行层合批。分层海水、光束、远景、沉船、珊瑚、潜艇和宝物均为原创程序绘制；音乐与音效为原创合成，不依赖外部美术或音频下载。运行时不需要 Python 依赖。

所有 UI 文字（中文、英文、数字和标点）使用工作区公共 `GoNotoKurrent-Regular.ttf`，由生成器栅格化成 `assets/deep-font.bin`。完整 TTF、OFL 1.1 和版权文件随安装包携带；设备从游戏图集绘制，不依赖系统字体。

- `src/game.cpp`：地图、菜单、潜航、事件和自动驾驶。
- `src/profile.cpp`：存档字段编码、校验和原子写入。
- `src/scene.cpp`：海底、实体、HUD、雷达和中文界面。
- `src/main.cpp`：SDL 生命周期、帧循环、音频与存档触发。
- `src/selftest.cpp`：玩法与存档的无窗口验收。
- `tools/gen_assets.py`：字形图集和 24 秒环境音乐生成。

重新生成素材需要隔离的 Pillow 环境，输出文件随源码提供：

```sh
uv venv build/deep-salvage-assets/.venv
uv pip install --python build/deep-salvage-assets/.venv/bin/python Pillow==12.3.0
build/deep-salvage-assets/.venv/bin/python games/deep-salvage/tools/gen_assets.py
```

[资源来源与许可](assets/LICENSE.md) · [设备验收记录](VALIDATION.md) · [Ports 部署手册](../../docs/device.md)
