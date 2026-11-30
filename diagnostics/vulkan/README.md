# Vulkan 诊断

Vulkan 1.0 管线用 GLSL 着色器绘制彩色三角形，将 RGBA8 图像拷入主机可见缓冲，并校验背景与三角形像素。默认将回读数据上传到 SDL2 纹理，在 R36S 上经 GLES2 和 KMSDRM 呈现。Esc、Start + Fn 或 Start + Select 退出。 [真机驱动与耗时](../../docs/hardware.md)

## 构建与打包

实验目标需显式配置。提供 Vulkan-Headers（例如发行版的 `libvulkan-dev` 头文件）。SDL2 通过现有工具链链接，Vulkan 在运行时加载。主机默认用 `libvulkan.so.1`，掌机默认用固件的 `libmali.so`。

```sh
cmake --preset host -DR36S_VULKAN_PROBE=ON
tools/r36s smoke vulkan-test
cmake --preset r36s -DR36S_VULKAN_PROBE=ON \
  -DR36S_VULKAN_INCLUDE_DIR=/path/to/Vulkan-Headers/include
tools/r36s check r36s
tools/r36s package vulkan-test
```

包内 `device.py smoke` 先运行无窗口像素自测，再经 SDL2 跑固定帧并检查 640×480 BMP。可以用 `R36S_VULKAN_LIBRARY` 指定另一套驱动。以下命令在设备已解包的目录执行。

```sh
probe=./r36s-vulkan-test/payload/run.sh
"$probe" --self-test
R36S_FRAMES=128 "$probe" --headless
R36S_FRAMES=128 "$probe" --half
R36S_FRAMES=128 "$probe" --coherent
R36S_FRAMES=128 R36S_SCREENSHOT=/tmp/vulkan.bmp "$probe"
R36S_VULKAN_LIBRARY=libvulkan.so.1 \
  VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json \
  R36S_FRAMES=128 "$probe" --headless
```

`--headless` 跳过 SDL2 窗口与翻页，未设置帧数时绘制一帧。`--half` 用 320×240 的 Vulkan 图像，显示时由 SDL2 放大。计时覆盖 Vulkan 提交、等待 fence 和回读同步。窗口模式另外列出 SDL2 纹理上传与绘制提交、`SDL_RenderPresent`，同步垂直刷新和延迟到翻页的绘制计入呈现时间。固定 128 帧的前 8 帧用于预热。

默认优先选择支持 CPU 缓存的回读内存。驱动给出非一致性内存时，诊断在 fence 完成后使对应 CPU 缓存失效。`--coherent` 优先申请带 `HOST_COHERENT` 属性的内存，用于比较驱动的两种映射。启动时会打印实际选中的属性。

## 内存复测

在 R36S 上，连续渲染时可以复用同一个 `VkInstance`、`VkDevice`、命令缓冲、fence 和回读缓冲。需要重建 Vulkan 设备时，诊断照常销毁所有 Vulkan 对象，并通过 `RTLD_NODELETE` 把 `libmali` 保留到进程退出。通过 `R36S_VULKAN_LIBRARY` 指定 Mali 时，使用 `libmali.so` 或保留 `libmali.so.*`、`libmali-*` 文件名的固件库路径。 [测量结果](../../docs/hardware.md#vulkan-内存)

`--reopen COUNT` 在同一进程中反复初始化、绘制并验证一帧，再销毁全部 Vulkan 对象。可以用它复测设备重建，也可以用 `R36S_FRAMES` 复测单设备连续提交。以下命令在设备已解包的目录运行。

```sh
probe=./r36s-vulkan-test/payload/run.sh
R36S_FRAMES=30000 "$probe" --headless
"$probe" --reopen 300 > /tmp/vulkan-reopen.log &
pid=$!
while [ -r "/proc/$pid/status" ]; do
  awk '/^VmSize:|^VmRSS:|^Threads:/' "/proc/$pid/status"
  sleep 1
done
wait "$pid"
```

在主机上，Mesa 26.3.1 Kisak 版的 Lavapipe 每次卸载会遗留驱动分配。LeakSanitizer 在绘制一帧后报 240 字节，反复 8 次报 1,920 字节。启用 ASan 的 CTest 在找到 Lavapipe 驱动清单时会选用该驱动，并让 Vulkan loader 保留驱动库映射。手动复测等价配置时，按系统实际路径设置 `VK_DRIVER_FILES`。

```sh
VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json \
  VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1 \
  ASAN_OPTIONS=detect_leaks=1 \
  ./build/asan/bin/r36s-vulkan-test/r36s-vulkan-test --reopen 40
```

### Lavapipe 源码修复

用 x86-64 Linux 上从源码构建的 Mesa 26.3.1 复现了两处泄漏。CPU 拓扑检测把 L3 缓存的亲和性掩码分配在堆上，卸载驱动时没有释放。绘制触发的 x86 运行时代码生成器释放了函数块，但一直持有分配表和 10 MiB 可执行映射。补丁从已有的 CPU 拓扑按需生成掩码，并在最后一个生成的函数释放时销毁分配表、解除映射。 [Mesa 26.3.1 补丁](patches/mesa-26.3.1-lavapipe-unload.patch)

使用 LLVM 21.1.8 构建无窗口版本。原版重开 8 次只初始化时泄漏 1,024 字节，绘制时泄漏 1,920 字节并残留 80 MiB 虚拟地址映射。补丁版重开绘制 100 次，动态链接器记录了 100 次卸载，LeakSanitizer 无报告。另测 4 个线程各重开 25 次，像素校验通过，退出前无该分配器残留的映射。SDL 纹理上传和 640×480 截图通过。

以下命令从工作区根目录运行。将 Mesa 26.3.1 源码解压到 `build/mesa-26.3.1`，并确保 Meson、Ninja、LLVM 开发文件、`glslangValidator` 和 Mesa 构建依赖可用。 [Mesa 26.3.1 源码](https://archive.mesa3d.org/mesa-26.3.1.tar.xz)

```sh
patch -d build/mesa-26.3.1 -p1 < diagnostics/vulkan/patches/mesa-26.3.1-lavapipe-unload.patch
meson setup build/lavapipe-fixed build/mesa-26.3.1 \
  -Dplatforms=[] -Dgallium-drivers=llvmpipe -Dvulkan-drivers=swrast \
  -Dglx=disabled -Degl=disabled -Dgbm=disabled -Dopengl=false \
  -Dgles1=disabled -Dgles2=disabled -Dllvm=enabled -Dshared-llvm=enabled \
  -Dvideo-codecs=[] -Dvalgrind=disabled
target=src/gallium/targets/lavapipe
manifest="$target/lvp_devenv_icd.$(uname -m).json"
ninja -C build/lavapipe-fixed "$target/libvulkan_lvp.so" "$manifest"
cmake --preset asan -DR36S_VULKAN_PROBE=ON
cmake --build --preset asan --target r36s-vulkan-test
env -u VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING -u LD_PRELOAD -u LSAN_OPTIONS \
  VK_DRIVER_FILES="$PWD/build/lavapipe-fixed/$manifest" ASAN_OPTIONS=detect_leaks=1 \
  ./build/asan/bin/r36s-vulkan-test/r36s-vulkan-test --reopen 100
```

## 着色器资源

GLSL 为本诊断编写，Vulkan 1.0 SPIR-V 由本目录的源文件生成，两者随仓库分发。修改 GLSL 后从仓库根目录重新生成。

```sh
for shader in diagnostics/vulkan/assets/triangle.vert diagnostics/vulkan/assets/triangle.frag; do
  glslangValidator -V --target-env vulkan1.0 "$shader" -o "$shader.spv"
done
```
