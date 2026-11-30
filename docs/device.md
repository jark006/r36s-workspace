# R36S 设备验证和 Ports

常用设备为 `192.168.43.201:8022` 上的 RemoteOps Agent，用户为 `ark`。连接后先用 `environment` 和只读命令确认系统、架构与挂载。RemoteOps 的 8022 是 Agent 端口。独立 SSH 传输使用设备自己的 SSH 配置。

Ports 用于成品游戏、可玩的 Demo 和实用应用。测试与探针放在 `/home/ark/r36s-debug/` 或设备临时目录，从包内运行。

## 试运行

```sh
tools/r36s bootstrap
tools/r36s package crystal-run
```

使用 RemoteOps 的 `upload_file` 将 `build/packages/r36s-crystal-run.tar.gz` 传到设备开发目录。下载截图用 `download_file`。测试目录取设备用户可写路径，下面以 `ark` 为例。

```sh
cd /home/ark/r36s-dev
tar -xzf r36s-crystal-run.tar.gz
python3 r36s-crystal-run/device.py verify
python3 r36s-crystal-run/device.py smoke --frames 120 --capture crystal-run.bmp
python3 r36s-crystal-run/device.py smoke --state pause --frames 4 --capture crystal-pause.bmp
```

设备工具使用 Python 3.11+ 标准库。图形验收以 KMSDRM 和 `libEGL.so` 启动，要求 640×480 BMP。音频探针走实际 ALSA 设备并生成 WAV。游戏默认静音验收，可用 `--audio` 验证打开设备和加载资源。可闻效果、实体按键与从 EmulationStation 点选后返回的体验需要物理验收。

## 运行测试与探针

在工作区用 `tools/r36s package gles-test` 生成包。上传到 `/home/ark/r36s-debug/` 后，在设备解包并运行。

```sh
cd /home/ark/r36s-debug
tar -xzf r36s-gles-test.tar.gz
python3 r36s-gles-test/device.py verify
python3 r36s-gles-test/device.py smoke --capture gles.bmp
r36s-gles-test/payload/run.sh --probe text
```

## 安装和恢复

在 CMake 注册时带有 `PORTS` 的项目可在设备试运行通过后执行安装。可用 `--ports-root` 指向另一个已存在的目录演练安装，或用 `--no-gamelist` 跳过菜单登记。登记时需要已有的 `gamelist.xml`，空测试目录可先写入 `<gameList/>`。

```sh
python3 r36s-crystal-run/device.py install --capture crystal-ports.bmp
```

安装器在设备上验证上传内容和启动器，再将校验过的文件放到 `/roms/ports/<name>/.releases/<sha256>/`，原子替换 `/roms/ports/<name>.sh`。根启动器通过截图验收后才登记菜单。故障会撤回此次根启动器切换。安装器之间通过挂载目录内的锁串行运行，修改 XML 前比较原始内容。新增条目后从 EmulationStation 刷新游戏列表。

存档位于 `/roms/ports/<name>/`，可以直接读取旧版存档。原启动器和本次修改前的菜单放在 `.backups/` 的安装记录里，安装日志给出对应路径。需要回到旧版本时，将那条记录里的启动器复制到 Ports 根目录的临时文件，再原子改名覆盖当前启动器。恢复菜单时应保留已产生的新游玩记录和其他条目。

```sh
ports=/roms/ports
name=r36s-crystal-run
# 换成本次安装日志所给路径
backup="$ports/$name/.backups/install-XXXXXXXX"
temporary=$(mktemp "$ports/.r36s-rollback.XXXXXX")
cp -p "$backup/$name.sh" "$temporary"
mv -f "$temporary" "$ports/$name.sh"
"$ports/$name.sh" --self-test
```

目标共享库由固件提供。若出现 `Can't load EGL/GL library`，查看启动器环境并在调试目录用 `r36s-gles-test` 对照。字体预览与性能采样从同一 GLES 启动器传入模式参数。串行运行图形程序。前端同时翻页时可能闪烁并拉低呈现速率。若固件提供 `Quit EmulationStation` 菜单项，可临时退出前端后从设备 shell 测帧率。 [GLES 诊断](../diagnostics/gles/)
