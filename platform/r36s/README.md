# R36S 交叉编译

`tools/r36s bootstrap` 下载 Arm GNU Toolchain 14.3.Rel1 的 x86_64→aarch64 版本，校验 Arm 发布的 SHA-256 后解压到 `toolchains/`。使用套件中的 AArch64 G++ 编译 GNU C++23。已有安装直接复用。可在 `cmake --preset r36s -DR36S_TOOLCHAIN_ROOT=/path/to/toolchain` 指定另一安装。

`r36s_program` 的 Release 可执行文件在链接时使用 `-s`，移除调试信息和普通符号表。

`sdl2/` 包含项目从 R36S 固件取得的 SDL 2.32.4 头文件与 AArch64 动态链接输入。`libSDL2.so` 的 SHA-256 为 `f06e06daaf7681aece218f65fec74e351cc07e1ebf0e280b0d66d5de64241de7`，SONAME 为 `libSDL2-2.0.so.0`。固件提供 SDL2、libstdc++、libgcc 等运行库。启用 OpenCV Mobile 的探针还使用固件的 libgomp。安装包带项目的原生二进制与资源。更换固件时可用 `R36S_SDL2_ROOT` 指向同结构的 SDL2 SDK。SDL 的许可说明随 SDK 保留。
