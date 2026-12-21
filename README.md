# windows-automuter

一个轻量的 Windows 后台工具，在用户锁屏或电脑睡眠时自动静音当前默认播放设备。

## 支持的 Windows 版本

- Windows 10（x64）
- Windows 11（x64）

当前版本面向上述 Windows 桌面系统构建，使用系统自带的 Universal CRT。参见 [Microsoft Universal CRT 部署说明](https://learn.microsoft.com/en-us/cpp/windows/universal-crt-deployment)。

## 构建

使用 CMake 和 MinGW-w64（确保工具在 `PATH` 中可调用）。

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## 使用

运行 `build/automuter.exe`，程序将在后台监听当前会话锁屏、解锁和系统睡眠的事件。锁屏或睡眠时静音当前默认播放设备，解锁会话时默认自动解除静音。

启动时默认在系统托盘（通知区域）显示图标。点击图标可打开菜单。

- **自动解除静音**：默认勾选。勾选时用户解锁会话后自动解除当前默认播放设备的静音，取消勾选后解锁时保持静音。设置立即生效并保存。
- **自启动 / Autostart / 自動啟動**：默认勾选，勾选表示已注册自启动，点击切换注册状态。在当前用户的 Startup 文件夹中创建或删除 `windows-automuter.lnk` 快捷方式，同时保存配置。可在资源管理器中通过 `shell:startup` 打开该目录。
- **隐藏托盘**：立即隐藏图标并保存配置，后台自动静音继续运行。
- **Language / 语言 / 語言**：选择 English、简体中文或繁體中文。首次运行使用英语，切换后立即生效并保存。
- **退出 automuter**：删除托盘图标并结束程序，停止自动静音和自动解除静音。

## 配置文件

首次运行时自动创建 `%USERPROFILE%\windows-automuter.ini`，默认内容为：

```ini
[automuter]
Language=en
TrayVisible=1
AutoUnmute=1
AutoStartup=1
```

旧版配置中的四个设置项在升级后会自动迁移到 `[automuter]`，其中 `Visible` 更名为 `TrayVisible`，已有取值会保留。

`Language` 支持 `en`（英语）、`zh-Hans`（简体中文）及 `zh-Hant`（繁体中文）。已有配置文件缺少此项，或语言代码无效时，程序使用并保存默认值 `en`。

`TrayVisible=1` 表示显示托盘，`TrayVisible=0` 表示隐藏托盘。隐藏后可通过任务管理器结束 `automuter.exe` 进程，将 `TrayVisible` 改为 `1`，然后重新运行程序以恢复托盘图标。

`AutoUnmute=1` 表示在用户解锁会话后自动解除静音，`AutoUnmute=0` 表示保持静音。已有配置文件缺少此项时，程序会在启动时补充默认值 `1`。仅在系统唤醒后完成会话解锁时才触发自动解除静音。

`AutoStartup=1` 表示启用自启动。程序每次启动时删除当前用户 Startup 文件夹中的旧 `windows-automuter.lnk`，重新创建带有当前可执行文件路径的启动快捷方式。快捷方式通过 Windows 自带的 PowerShell 隐藏运行，检查可执行文件是否存在；存在时启动程序，缺失时自动删除该快捷方式。

`AutoStartup=0` 表示禁用自启动，程序启动时会移除该快捷方式。已有配置文件缺少此项时，会补充默认值 `1`。
