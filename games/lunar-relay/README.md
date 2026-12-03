# Lunar Relay（月面中继站）

驾驶月球车在十座月面站点之间投递电池，让每一座中继塔重新上线。每座塔需要 3–4 枚电池，货舱初始只有两格；靠近待上线的塔会自动卸货，塔满电后亮起光柱。每上线一座塔延长 18–30 秒，全部塔上线即完成站点。时间耗尽则任务失败，可以整站重试。

采用第三人称跟随视角，相机始终围绕月球车。左摇杆按当前视角方向移动，车头转向移动方向；右摇杆水平旋转视角、上下调整俯仰。松开右摇杆会保留视角，岩石挡住镜头时相机会自动拉近，紧贴岩石时抬高镜头。暂停时视角冻结，重新开始会恢复初始视角。

## 玩法

- **战役**：静海、环形山链、月溪峡谷、岩屑场、永夜带边缘、雨海荒原、第谷辐射纹、南极永夜坑、熔岩管遗址和风暴洋中继枢纽。站点从 90 m 到 140 m 见方，包含高度场地形、环形山、月溪、岩屑和熔岩管废墟。每完成一站解锁下一站。
- **电池**：标准电池照常投递；每枚重型电池让车速降低 20%；满电电池投递时额外增加 12 秒；不稳定电池会在货舱里持续放电。B 键丢弃最后一枚电池，掉落的电池可以捡回。
- **环境压力**：尘海让加速失效并减速；耀斑预警后必须躲进塔下、拱门或岩石背光面；月震的震波会推开月球车；失控探测车会撞掉一枚电池；永夜带的寒冷区域让充能变慢；静电尘暴会吞没视野。升级导航天线可以提前获得耀斑预警。
- **成长**：站点里散落废料晶体，完成站点还会按剩余时间评为 C/B/A/S 并获得奖励。升级车库有电机、电池组、货舱、车灯、磁臂、悬挂、抗震底盘、防撞杠、导航天线和散热器十项，每项三级，在所有站点和无尽班次中生效。
- **评价**：每站记录最高评价和三枚奖章——零碰撞、全废料、无损伤。五站通关后解锁无尽班次；十站全部上线后进入结局。

菜单流程：标题页可继续战役、选择站点、进入升级车库、开始无尽班次、查看操作说明、打开设置或退出。设置可在半分辨率（约 60 帧）和全分辨率之间切换。暂停菜单可继续、重新开始、查看操作说明、打开设置或返回主菜单，放弃进度前会再次确认。

| 操作 | R36S | 键盘 |
| --- | --- | --- |
| 驾驶、选择菜单项 | 左摇杆或方向键 | WASD 或方向键 |
| 旋转视角、调整俯仰 | 右摇杆 | J / L 左右旋转，I / K 上下调整 |
| 确认、按住加速 | A | Space 或 Z |
| 丢弃最后一枚电池、返回或取消 | B | X 或 Backspace |
| 切换目标：最近的电池或中继塔 | Select | Tab |
| 暂停或继续 | Start | Enter |
| 退出 | Start + Select 或 Start + Fn | Esc |

进度保存在 `R36S_SAVE_DIR` 下的 `r36s-lunar-relay.sav`，记录升级、废料、站点解锁、最高评价、奖章、最佳班次和画面设置。存档是带校验和的定长记录，写入时先写临时文件再原子替换；记录损坏或校验失败时回退到新进度。自测、固定帧、自动游玩和调试入口不写正式存档。

## 构建与运行

主机需要 Vulkan-Headers 和 Vulkan 运行时，例如 Ubuntu 的 `libvulkan-dev` 和 `mesa-vulkan-drivers`。在工作区根目录运行以下命令。`R36S_LUNAR_RELAY` 默认开启，没有 Vulkan-Headers 或暂时不构建该游戏时可传 `-DR36S_LUNAR_RELAY=OFF`。旧选项名 `R36S_VULKAN_DEMO` 会在配置时自动迁移。

```sh
cmake --preset host
tools/r36s build host lunar-relay
build/host/bin/r36s-lunar-relay/r36s-lunar-relay
tools/r36s smoke lunar-relay --frames 1000
```

交叉编译时，`R36S_VULKAN_INCLUDE_DIR` 指向独立 Vulkan-Headers 的 `include` 目录。安装包由现有 Ports 安装器处理。 [设备部署手册](../../docs/device.md)

```sh
cmake --preset r36s -DR36S_VULKAN_INCLUDE_DIR=/path/to/Vulkan-Headers/include
tools/r36s check r36s
tools/r36s package lunar-relay
```

## Vulkan 验证

游戏的 3D 场景由 Vulkan 1.0 绘制，使用 16 位索引、动态实例缓冲、相机 push constant 和深度附件。主机默认加载 `libvulkan.so.1`，R36S 则加载固件的 `libmali.so`。可以用 `R36S_VULKAN_LIBRARY` 覆盖。SDL2 为 640×480 屏幕绘制 HUD，将 Vulkan 回读的 RGBA 图像经 GLES2/KMSDRM 呈现。 [固件的 Vulkan 驱动与显示能力](../../docs/hardware.md#vulkan-驱动和呈现)

- 场景默认按半分辨率绘制，设置页可切到 640×480；`--half-res` 可强制半分辨率。
- `--self-test` 在无窗口下验证地图生成与可达性、全部十站和无尽模式的自动通关、电池投递与续时、四种电池、六类危险、升级购买、存档校验、菜单流程、相机跟随、视角方向移动和俯仰限制，并检查 Vulkan 像素的深度遮挡、实例位置和车灯。
- `--headless` 跳过 HUD 和屏幕呈现。默认绘制一帧，或用 `R36S_FRAMES` 指定帧数。配合 `R36S_SCREENSHOT` 保存 Vulkan 原始分辨率的 BMP。
- `R36S_AUTOPLAY=1` 自动驾驶到终局。`R36S_DEBUG_STATE` 支持 `title`、`sites`、`upgrades`、`settings`、`ending`、`endless`、`play`、`pause`、`over`、`lost`、`fx`、`night` 和 `flare`；`play`、`pause`、`night` 和 `flare` 可以用 `R36S_SITE=0..9` 指定站点。

在设备解包后可运行固定帧测试。终端输出跳过前 8 帧后各阶段的平均帧耗时。两个档位都用垂直同步，固定步长只影响游戏模拟。

```sh
launcher=./r36s-lunar-relay/payload/run.sh
R36S_FRAMES=360 R36S_FIXED_DELTA_MS=16 R36S_AUTOPLAY=1 "$launcher"
R36S_FRAMES=360 R36S_FIXED_DELTA_MS=16 R36S_AUTOPLAY=1 "$launcher" --half-res
```

## 资源

场景模型由 [scene.cpp](src/scene.cpp) 生成，站点布局和地形由 [site.cpp](src/site.cpp) 确定。月面纹理、光照和雾由项目自编 GLSL 生成，源码与编译后的 Vulkan 1.0 SPIR-V 随项目分发。SDL 界面使用系统字体按显示字号绘制。 [字体说明](../../runtime/assets/fonts/README.md)

背景音乐由 [tools/gen_music.py](tools/gen_music.py) 用标准库生成，输出 `assets/music.wav`。引擎、拾取、投递、塔上线、耀斑和月震音效由 [audio.cpp](src/audio.cpp) 合成。

```sh
python3 games/lunar-relay/tools/gen_music.py --out games/lunar-relay/assets/music.wav
for shader in games/lunar-relay/assets/relay.vert games/lunar-relay/assets/relay.frag; do
  glslangValidator -V --target-env vulkan1.0 "$shader" -o "$shader.spv"
done
```
