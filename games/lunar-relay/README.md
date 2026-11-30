# Lunar Relay（月面中继站）

驾驶月球车绕开岩石，在 32 秒内回收五枚金色电池并驶回起降台。回收完成后，起降台会亮起青色。加速会消耗储能，松开加速键即可充能。

采用第三人称跟随视角，相机始终围绕月球车。左摇杆按当前视角方向移动，车头转向移动方向；右摇杆水平旋转视角、上下调整俯仰。松开右摇杆会保留视角，岩石挡住镜头时相机会自动拉近，紧贴岩石时抬高镜头。暂停时视角冻结，重新开始会恢复初始视角。

| 操作 | R36S | 键盘 |
| --- | --- | --- |
| 驾驶、选择菜单项 | 左摇杆或方向键 | WASD 或方向键 |
| 旋转视角、调整俯仰 | 右摇杆 | J / L 左右旋转，I / K 上下调整 |
| 确认、按住加速 | A | Space 或 Z |
| 暂停或继续 | Start | Enter |
| 返回上一级、取消确认、从暂停菜单继续 | B | X 或 Backspace |
| 退出 | Start + Select 或 Start + Fn | Esc |

主菜单可开始任务、查看操作说明或退出。暂停菜单可继续、重新开始、查看操作说明或返回主菜单，放弃进度前会再次确认。结算页可重试、返回主菜单或退出。所有页面的右上角显示实测 FPS，约每三分之一秒更新一次。

## 构建与运行

主机需要 Vulkan-Headers 和 Vulkan 运行时，例如 Ubuntu 的 `libvulkan-dev` 和 `mesa-vulkan-drivers`。在工作区根目录运行以下命令。

```sh
cmake --preset host -DR36S_VULKAN_DEMO=ON
tools/r36s build host lunar-relay
build/host/bin/r36s-lunar-relay/r36s-lunar-relay
tools/r36s smoke lunar-relay --frames 1000
```

交叉编译时，`R36S_VULKAN_INCLUDE_DIR` 指向独立 Vulkan-Headers 的 `include` 目录。安装包由现有 Ports 安装器处理。 [设备部署手册](../../docs/device.md)

```sh
cmake --preset r36s -DR36S_VULKAN_DEMO=ON \
  -DR36S_VULKAN_INCLUDE_DIR=/path/to/Vulkan-Headers/include
tools/r36s check r36s
tools/r36s package lunar-relay
```

## Vulkan 验证

游戏的 3D 场景由 Vulkan 1.0 绘制，使用 16 位索引、动态实例缓冲、相机 push constant 和深度附件。主机默认加载 `libvulkan.so.1`，R36S 则加载固件的 `libmali.so`。可以用 `R36S_VULKAN_LIBRARY` 覆盖。SDL2 为 640×480 屏幕绘制 HUD，将 Vulkan 回读的 RGBA 图像经 GLES2/KMSDRM 呈现。 [固件的 Vulkan 驱动与显示能力](../../docs/hardware.md#vulkan-驱动和呈现)

- 默认按屏幕原生的 640×480 绘制场景。用 `--half-res` 可切换到 320×240 以比较性能。
- `--self-test` 在无窗口下验证回收、返航、超时、碰撞、加速、菜单、相机跟随、视角方向移动和俯仰限制，并检查 Vulkan 像素的深度遮挡和实例位置更新。
- `--headless` 跳过 HUD 和屏幕呈现。默认绘制一帧，或用 `R36S_FRAMES` 指定帧数。配合 `R36S_SCREENSHOT` 保存 Vulkan 原始分辨率的 BMP。
- `R36S_AUTOPLAY=1` 自动驾驶到终局。`R36S_DEBUG_STATE` 支持 `title`、`help`、`play`、`pause`、`over`、`lost` 和 `fx`。`fx` 从回收一枚电池后的状态开始。

在设备解包后可运行固定帧测试。终端输出跳过前 8 帧后各阶段的平均帧耗时。两个档位都用垂直同步，固定步长只影响游戏模拟。

```sh
launcher=./r36s-lunar-relay/payload/run.sh
R36S_FRAMES=360 R36S_FIXED_DELTA_MS=16 R36S_AUTOPLAY=1 "$launcher"
R36S_FRAMES=360 R36S_FIXED_DELTA_MS=16 R36S_AUTOPLAY=1 "$launcher" --half-res
```

## 资源

场景模型由 [scene.cpp](src/scene.cpp) 生成。月面纹理、光照和雾由项目自编 GLSL 生成，源码与编译后的 Vulkan 1.0 SPIR-V 随项目分发。界面图集使用 18 px Noto Sans CJK SC 和 16 px DejaVu Sans Mono。 [字体许可](../../runtime/README.md)

```sh
for shader in games/lunar-relay/assets/relay.vert games/lunar-relay/assets/relay.frag; do
  glslangValidator -V --target-env vulkan1.0 "$shader" -o "$shader.spv"
done
```

更新界面文案后，从项目根目录重新生成字形资源。生成器需要 Pillow，Noto Sans CJK 的系统字体集合使用索引 2 的简体字形。

```sh
glyphs=$(python3 - <<'PY'
from pathlib import Path

source = Path("games/lunar-relay/src")
glyphs = {char for path in source.iterdir() if path.suffix in (".cpp", ".hpp")
          for char in path.read_text(encoding="utf-8") if not char.isascii()}
print("".join(sorted(glyphs)))
PY
)
python3 runtime/tools/gen_font.py --out games/lunar-relay/assets/relay-font.bin \
  --ascii-font /usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf \
  --cjk-font /usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc \
  --cjk-index 2 --cjk-size 18 --ascii-size 16 --cjk-chars "$glyphs"
```
