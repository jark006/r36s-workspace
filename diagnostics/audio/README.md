# 音频探针

`r36s-audio-probe` 报告 SDL 音频后端、实际设备参数和首个回调延迟，并对比 callback 帧数和 queue 缓冲排空时间。图形界面显示当前测试阶段和进度，按 B、Start + Select 或 Start + Fn 可停止，测试完成后自动退出。用 `--headless` 直接运行音频测试，或用 `--visual` 显示测试进度。用 `R36S_AUDIO_PROBE_SECONDS` 调节回调采样时长，默认 3 秒，范围 0.2–30 秒。用 `R36S_AUDIO_PROBE_WAV` 把测试音写成 WAV，设置后默认使用无窗口模式。

`tools/r36s smoke audio-probe` 在主机使用 dummy。设备包解压到调试目录后，`device.py smoke` 使用实际 ALSA 并保留 WAV。可听效果以掌机扬声器验证为准。 [设备部署手册](../../docs/device.md#运行测试与探针) · [平台记录](../../docs/hardware.md)
