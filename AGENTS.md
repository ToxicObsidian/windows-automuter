# windows-automuter

## 开发目标

- 构建轻量的 Windows 后台工具，使用 C/C++ 开发。
- 用户锁屏或系统进入睡眠时，将当时的默认音频输出设备静音。
- 解锁或唤醒后保留静音状态，由用户自行恢复声音。
- 尽量减少资源占用和第三方依赖，使用事件驱动的方式处理系统状态变化。

## 架构

- **事件监听**：使用不可见的 Win32 顶层窗口和消息循环，通过 `WTSRegisterSessionNotification` 订阅当前用户会话的锁屏事件，通过 `WM_POWERBROADCAST` 接收系统睡眠事件。
- **音频控制**：使用 Windows Core Audio API，在收到事件时获取当前默认播放设备（`IMMDeviceEnumerator::GetDefaultAudioEndpoint`），通过 `IAudioEndpointVolume::SetMute` 设置设备静音。
- **生命周期**：程序在当前用户会话内运行，初始化 COM 和事件监听，在退出时释放接口并注销通知。
- **项目结构**：应用入口、系统事件处理和音频控制位于 `src/`，使用 CMake 管理构建。
