# 多媒体诊断

`r36s-media-test --self-test` 运行 PNG 编解码、OpenCV 灰度转换、Vorbis 解码、glTF 顶点读取与 GLM 变换、MPEG-1 视频解码、Eigen 最小二乘和 Abseil 容器与字符串操作。窗口持续呈现放大的视频首帧与变换后的模型。掌机按 B、Start + Select 或 Start + Fn 退出，键盘按 Esc。固定帧模式从渲染器回读并保存 640×480 BMP。 [依赖配置](../../third_party/)

测试模型为本诊断编写的三角形。视频和音频由 FFmpeg 测试信号生成，随仓库分发。从工作区根目录重建媒体文件。

```sh
ffmpeg -f lavfi -i 'testsrc2=size=160x120:rate=25' -t 0.24 -an \
  -c:v mpeg1video -q:v 4 -f mpeg diagnostics/media/assets/test-pattern.mpg
ffmpeg -f lavfi -i 'sine=frequency=440:sample_rate=22050:duration=0.10' \
  -c:a libvorbis diagnostics/media/assets/test-tone.ogg
```
