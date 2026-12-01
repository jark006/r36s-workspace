# 山海修理铺 · Coast Workshop

开着流动修理车，从青溪村沿公路、渡船和铁路道口前往白岬。六个地区各有一张 1280 × 960 的滚动地图。沿途可以帮居民处理 36 项委托，找 18 张明信片和 18 个补给箱。

旅程没有倒计时或失败惩罚。靠近设施按 A，先听居民描述故障，再进入检修台。按线索选零件、接线路或校准仪表，按 R1 试机。备件可以直接换好当前一项，每次修理成功和打开补给箱都会获得备件。可以随时离开，回来时各部件保留上次的状态。

维修会开放新的道路，也会让停航的渡船、旧站的列车和白岬灯塔重新工作。修好白岬广播站后，各地会收到青溪村的点歌《过溪》。到白岬后先修好海风发电机，再点亮灯塔。结尾后可以继续补齐委托和明信片，或回访居民。靠近各地停车点按 A 登记，在已登记的停车点打开地图，就能前往其他已登记且道路已通的停车点。

## 操作

| 操作 | R36S | 键盘 |
| --- | --- | --- |
| 驾车、选择 | 十字键或左摇杆 | 方向键或 WASD |
| 交谈、拾取、确认 | A | Z 或空格 |
| 退出当前界面 | B | X 或退格 |
| 地图 | Select | Tab |
| 试机、前往停车点 | R1 | E |
| 使用备件、打开明信片册 | L1 | Q |
| 暂停、原地存档、存档并退出 | Start | Enter |
| 退出 | Start + Select 或 Start + Fn | Esc |

检修台用上下键切换部件，左右键或 A 调节。地图上选已到访地区按 A 查看委托，再按 A 标记或取消当前选中的委托。车载小地图会显示本地委托和道路开闭状态。

打开暂停菜单时会存档，菜单也提供「原地存档」和「存档并退出」。驶入新区、修好设施和拾取物品时自动存档，沿路每 10 秒检查一次位置变化。重新打开游戏可从原位置继续，进行中的检修台会恢复当前部件和设置。存档含各委托的调节状态、路线、明信片、补给箱、停车点和目的地标记。渡船过场中保存的坐标是抵达后的码头。

## 构建与验收

从工作区根目录执行。

```sh
tools/r36s build host coast-workshop
build/host/bin/r36s-coast-workshop/r36s-coast-workshop
build/host/bin/r36s-coast-workshop/r36s-coast-workshop --self-test
tools/r36s smoke coast-workshop --state play
tools/r36s smoke coast-workshop --state repair
tools/r36s smoke coast-workshop --state map
tools/r36s check r36s
tools/r36s package coast-workshop
```

自测覆盖三个检修类型、通行条件、渡船、停车点、委托标记、收集和存档恢复。自动游玩通过实际驾车和检修输入完成全部委托及收集。固定帧、场景截图和自动游玩使用独立进度。场景名可通过 `--help` 查看。正式存档是 `r36s-coast-workshop.sav`，采用带 FNV-1a 校验的 128 字节小端格式，通过运行层原子写入。 [运行参数](../../docs/development.md) · [掌机安装](../../docs/device.md)

## 技术与素材

C++23、SDL2 和 GLES 2.0，输出分辨率 640 × 480。地图、车辆、设施、UI 美术、委托文案和循环曲《从青溪到海边》《过溪》均为本项目原创。UI 使用工作区的 Go Noto Kurrent 字体，原字体、OFL 许可和版权文件随包分发。 [字体来源与许可](../../runtime/assets/fonts/README.md)

用下面的命令重建字形图集和原声音轨。游戏运行时只读取生成的资源。

```sh
uv venv build/coast-workshop-assets/.venv
uv pip install --python build/coast-workshop-assets/.venv/bin/python Pillow==12.3.0
build/coast-workshop-assets/.venv/bin/python games/coast-workshop/tools/gen_assets.py
```
