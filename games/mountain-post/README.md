# 山间邮局 · Mountain Post

一条没有倒计时的山村送信路线。从邮局出发，沿主路向西去风铃坡、向东去溪桥。按信封上的线索观察门前的东西，走近门口投递。四户人家各有一封回信，送齐后回邮局点灯。结尾之后可以在暮色里继续散步、翻看回信，或从暂停菜单再送一次。

| 操作 | R36S | 键盘 |
| --- | --- | --- |
| 移动 | 十字键或左摇杆 | 方向键或 WASD |
| 敲门、递信、确认 | A | Z 或空格 |
| 打开邮包、取消 | B | X 或退格 |
| 邮包翻页 | 左右键、左摇杆或 L1 / R1 | 左右键或 Q / E |
| 暂停 | Start | Enter |
| 退出 | Start + Select 或 Start + Fn | Esc |

选中未送出的信封后按 A 切换投递目标。敲错门只会显示提示。每次投递和点灯后自动保存。中途重新进入时，从上次送达的门口继续。完成点灯后从邮局继续散步。

本项目以 GNU C++23、SDL2、GLES 2.0 和 640×480 为基线。山村、人物和动画由项目代码绘制。配乐是模块内谱写并合成的 24 秒拨弦循环。字体图集由工作区 Go Noto Kurrent 字体生成，完整字体及 SIL OFL 1.1 随包分发。 [字体来源与许可](../../runtime/assets/fonts/README.md)

从工作区根目录运行。

```sh
tools/r36s build host mountain-post
build/host/bin/r36s-mountain-post/r36s-mountain-post
build/host/bin/r36s-mountain-post/r36s-mountain-post --self-test
tools/r36s smoke mountain-post --state satchel
tools/r36s smoke mountain-post --frames 120 --audio
tools/r36s package mountain-post
```

场景参数支持 `title`、`play`、`slope`、`bridge`、`satchel`、`reply`、`pause` 和 `over`。无场景参数的截图命令启用自动游玩。自测覆盖整条路线、切换信件、敲错门、地形边界、存档恢复和重新送信。固定帧、自动游玩和指定调试场景会隔离正式存档。正常存档文件名为 `r36s-mountain-post.sav`。 [调试参数](../../docs/development.md) · [真机与 Ports](../../docs/device.md)

修改信件文案或配乐后，可从原始文案和谱面重新生成资源。

```sh
uv venv build/mountain-post-assets/.venv
uv pip install --python build/mountain-post-assets/.venv/bin/python Pillow==12.3.0
build/mountain-post-assets/.venv/bin/python games/mountain-post/tools/gen_assets.py
```
