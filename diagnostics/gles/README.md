# GLES 诊断

`r36s-gles-test` 在同一个程序中验证 SDL、KMSDRM、EGL、OpenGL ES 与渲染性能。启动后默认打开 3D 场景。

| 模式 | 用途 |
| --- | --- |
| `--probe scene`（默认） | 显示低多边形 3D 场景，验证输入、深度缓冲和截图 |
| `--probe text` | 预览 16 px 中文、ASCII 字形和二维批处理，显示帧时长与 draw call 数 |
| `--probe bench` | 测量清屏、全屏填充、批处理、独立 draw call、字形和纹理上传 |
| `--probe pipeline` | 测量运行层的 2D 索引批处理，以及 3D 直出、等分辨率离屏、75% 和 50% 离屏合成 |

场景和字体预览可按 Esc 或 Start + Fn 退出，支持 `R36S_FRAMES` 与 `R36S_SCREENSHOT`。场景也支持 `R36S_AUTOPLAY=1`。给字体和基准传入 `--font PATH` 可更换图集，`R36S_GLES_PROBE_FILTER=nearest` 可切换到最近邻采样。

从项目根目录运行 `tools/r36s smoke gles-test`，生成场景和字体截图。掌机解包后可从调试目录选择模式。 [设备部署手册](../../docs/device.md#运行测试与探针)

```sh
probe=/home/ark/r36s-debug/r36s-gles-test/payload/run.sh
R36S_FRAMES=30 R36S_SCREENSHOT=/tmp/gles-text.bmp \
  "$probe" --probe text
R36S_GLES_PROBE_BENCH_FRAMES=30 "$probe" --probe bench
R36S_GLES_PROBE_BENCH_FRAMES=120 "$probe" --probe pipeline
```

两个基准均用 `R36S_GLES_PROBE_BENCH_FRAMES` 设置每个场景的采样帧数。`pipeline` 每组预热 16 帧，每帧绘制后调用 `glFinish`，计时包含 2D 合成和文字提交。该模式不翻页，输出渲染耗时。 [Mali-G31 实测](../../docs/hardware.md)

基准默认每个场景采样 60 帧。随包图集保留原基准的字形范围；用运行层生成器重建历史图集时显式指定 `--ascii-font /usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf --cjk-font /usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc --cjk-chars '中文位图字体像素血量得分关卡暂停确认返回按键摇杆音效存档掌机×，。、：·'`。 [字体生成器](../../runtime/tools/gen_font.py) · [硬件基线](../../docs/hardware.md)
