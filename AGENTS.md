# windows-automuter

## 开发目标

- 构建轻量的 Windows 后台工具，使用 C/C++ 开发。
- 用户锁屏或系统进入睡眠时，将当时的默认音频输出设备静音。
- 用户解锁会话时默认自动解除当前默认音频输出设备的静音，可通过设置关闭此功能。
- 运行期间监听默认音频输出设备切换，锁屏时自动静音新切入的设备，解锁后切回本次运行中已被静音的设备时按配置解除静音。
- 锁屏期间每 5 秒检查当前默认输出设备的静音状态，发现已解除静音时重新静音。
- 锁屏时暂停当前 GSMTC 媒体会话，发布临时 SMTC 媒体信息，解锁后移除占位会话并恢复本次自动暂停的播放。
- 尽量减少资源占用和第三方依赖，使用事件驱动的方式处理系统状态变化。

## 架构

- **事件监听**：使用不可见的 Win32 顶层窗口和消息循环，通过 `WTSRegisterSessionNotification` 订阅当前用户会话的锁屏和解锁事件，通过 `WM_POWERBROADCAST` 接收系统睡眠事件。
- **音频控制**：通过 `IMMNotificationClient` 监听默认播放设备变化，将通知转发到窗口线程统一处理。使用 `IMMDeviceEnumerator::GetDefaultAudioEndpoint` 获取当前输出设备，以终结点 ID 记录本次运行中尚待解除静音的设备，并通过 `IAudioEndpointVolume::GetMute` 和 `SetMute` 检查与控制静音状态。锁屏时启动 5 秒窗口定时器，解锁或退出时停止定时检查。
- **实验性媒体控制**：使用 C++/WinRT 的 `GlobalSystemMediaTransportControlsSessionManager` 获取当前媒体会话。通过窗口的 SMTC interop 接口提供临时媒体会话，异步处理暂停及恢复请求，避免阻塞窗口消息循环。每次发布占位会话时读取可选的 `[SMTC]` 元数据配置，按媒体类型设置属性与本地缩略图。
- **系统托盘**：使用 Win32 Shell 通知区域图标提供退出、隐藏托盘、自动解除静音及自启动管理菜单，在菜单顶部显示编译时从 Git 获取的版本号，在程序退出时删除图标。图标以 Windows 资源形式嵌入可执行文件。
- **国际化**：集中管理英语、简体中文和繁体中文的界面文本，默认使用英语。通过托盘语言子菜单即时切换语言，并持久化到 INI 配置文件。
- **配置与自启动**：在当前用户主目录保存 `windows-automuter.ini`，统一在 `[automuter]` 中持久化 `Language`、`TrayVisible`、`AutoUnmute` 和 `AutoStartup`。自启动默认开启，每次启动时按配置刷新或移除当前用户 Startup 文件夹中的 `windows-automuter.lnk`。快捷方式通过系统 PowerShell 检查当前可执行文件的路径，存在时启动程序，缺失时删除自身。
- **生命周期**：程序在当前用户会话内单实例运行，初始化 COM 和事件监听，在退出时释放接口并注销通知。
- **项目结构**：应用入口和系统事件处理位于 `src/main.cpp`，音频监听与控制、实验性媒体控制、托盘、配置及国际化分别位于 `src/audio.cpp`、`src/pseudo_smtc.cpp`、`src/tray.cpp`、`src/settings.cpp` 和 `src/i18n.cpp`，图标等 Windows 资源位于 `resources/`。使用 CMake 管理构建，默认可执行文件名为 `automuter.exe`。
