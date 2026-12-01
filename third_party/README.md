# 游戏开发库

通过 `R36S_THIRD_PARTY` 启用。CMake 首次配置时下载下表的固定版本并校验 SHA-256。游戏用 `r36s_program(... LIBRARIES ...)` 链接所需目标。

| 依赖 | 版本 | CMake 目标 | 用途 |
| --- | --- | --- | --- |
| OpenCV Mobile | v38 / 5.1.0 | `r36s::opencv` | CPU 图像处理，默认导出 imgproc 及其依赖 |
| stb | `6b5799ba` | `r36s::stb` | 图像读写、TrueType 栅格化和 Ogg Vorbis 解码 |
| GLM | 1.0.3 | `r36s::glm` | 向量、投影、变换矩阵 |
| cgltf | 1.15 | `r36s::cgltf` | glTF 2.0 模型、网格与属性加载 |
| pl_mpeg | `c871f2be` | `r36s::pl_mpeg` | MPEG-1 视频和 MP2 音频解码 |
| Eigen | 5.0.1 | `r36s::eigen` | 线性代数、分解、最小二乘 |
| Abseil | 20260107.1 | `absl::*` | 容器、字符串、哈希等 C++ 组件 |

OpenCV Mobile 使用上游 Linux x86_64（Ubuntu 22.04）或 AArch64（Debian Bookworm）静态 SDK。可用 `-DR36S_OPENCV_MOBILE_ROOT=...` 指向同版本、同目标架构的已解压 SDK。AArch64 SDK 依赖固件的 `libgomp.so.1`。stb、cgltf 和 pl_mpeg 的实现各自集中在一个 C++ 编译单元。使用 stb Vorbis API 时，先定义 `STB_VORBIS_HEADER_ONLY` 再包含 `<stb_vorbis.c>`。

共用字体渲染直接编译仓库内的 stb_truetype v1.26。当前副本用字体目录的表长度限制 CFF 读取范围，保留上游 MIT 与公共领域双许可。SHA-256 为 `94cfe9af5464a8d1cf3dd63ab7e05f7fc9896ecc6e30e20b66c9f9af6f21d31f`。 [上游](https://github.com/nothings/stb) · [源码与许可](vendor/stb/stb_truetype.h)

```sh
cmake --preset host -DR36S_THIRD_PARTY=ON
tools/r36s smoke media-test
cmake --preset r36s -DR36S_THIRD_PARTY=ON
tools/r36s check r36s
tools/r36s package media-test
```

随多媒体探针打包的 `THIRD_PARTY_NOTICES.txt` 汇总上游许可证。将第三方库发布到新游戏时，可以把 `${R36S_THIRD_PARTY_NOTICES}` 加入程序的 `ASSETS`。 [多媒体诊断](../diagnostics/media/)
