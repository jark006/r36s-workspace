# 星舰突击 · Star Rift

第三人称太空射击。星舰在画面平面内移动，按住射击每 0.16 秒发出双发，对前方窄锥内目标微调瞄准。敌机逼近时需要躲避，击落一架加 10 分，每击落 10 架推进一波。撞机扣命并短暂无敌，三条命用尽后结算。

| 操作 | R36S | 键盘 |
| --- | --- | --- |
| 移动、菜单选择 | 左摇杆或十字键 | 方向键或 WASD |
| 射击、确认 | A | Z 或 Space |
| 返回 | B | X 或 Backspace |
| 暂停 | Start | Enter |
| 退出 | Start + Select 或 Start + Fn | Esc |

主菜单可查看操作说明。暂停菜单可继续、重开、回主菜单或退出，结束当局前会再次确认。结算页显示得分和波次，右下角显示实时 FPS。最高分使用 `STAR` v1 存档 `r36s-star-rift.sav`。游戏用线段扫掠检测弹丸与敌机碰撞，3D 深度、雾和粒子绘制之后再绘制 2D HUD。

从仓库根目录运行 `tools/r36s smoke star-rift --state fx --frames 8` 检查星野、敌机、粒子和 HUD。可用场景为 `title`、`play`、`pause`、`over`、`fx`、`sfx`。音乐由仓库内生成器合成，可用 `R36S_STAR_RIFT_MUSIC` 指定 WAV。

默认以窗口原分辨率直接渲染。可设 `R36S_STAR_RIFT_RENDER_SCALE=75` 或 `50` 试用离屏通道。参数接受 25–100 的整数百分比。75% 和 50% 分别用 480×360 和 320×240 绘制 3D，再以双线性采样放大，HUD 和截图均为 640×480。离屏目标创建失败时回退至直出。

```sh
python3 games/star-rift/tools/gen_music.py --out games/star-rift/assets/music.wav
tools/r36s package star-rift
```

[调试参数](../../docs/development.md) · [真机与 Ports](../../docs/device.md)
