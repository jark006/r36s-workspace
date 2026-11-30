# 水晶猎手 · Crystal Run

俯视角收集与躲避。场上维持 4 颗水晶，收集后加分并重新生成。敌人从边缘出现，追击速度和生成频率逐步提升。碰撞扣除一条命并触发无敌、击退和震屏。三条命用尽后进入结算。

| 操作 | R36S | 键盘 |
| --- | --- | --- |
| 移动、菜单选择 | 左摇杆或十字键 | 方向键或 WASD |
| 确认 | A | Z 或 Space |
| 返回 | B | X 或 Backspace |
| 暂停 | Start | Enter |
| 退出 | Start + Select 或 Start + Fn | Esc |

主菜单可查看操作说明。暂停菜单可继续、重开、回主菜单或退出，结束当局前会再次确认。结算页可重试或返回。右下角显示实时 FPS。`r36s-crystal-run.sav` 使用 12 字节的 `R36S` v1 格式保存最高分。

从仓库根目录运行 `tools/r36s smoke crystal-run --state fx --frames 8` 检查粒子和震屏。可用场景包括 `title`、`play`、`pause`、`over`、`fx`、`sfx`。音乐默认随包加载，可用 `R36S_CRYSTAL_RUN_MUSIC` 指定 WAV。16 秒单声道芯片音乐由仓库内生成器合成。

```sh
python3 games/crystal-run/tools/gen_music.py --out games/crystal-run/assets/music.wav
tools/r36s package crystal-run
```

[调试参数](../../docs/development.md) · [真机与 Ports](../../docs/device.md)
