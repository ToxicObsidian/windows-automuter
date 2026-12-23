# windows-automuter

[English](README.md)

一个轻量的 Windows 后台工具，在用户锁屏或电脑进入睡眠时自动静音默认播放设备，并可在用户解锁会话时自动解除静音。

## 支持的 Windows 版本

- Windows 10（x64）
- Windows 11（x64）

程序使用上述 Windows 版本自带的 Universal CRT。参见 [Microsoft Universal CRT 部署说明](https://learn.microsoft.com/en-us/cpp/windows/universal-crt-deployment)。

## 构建

使用 CMake、Git 和 MinGW-w64，并确保均可通过 `PATH` 调用。媒体控制需要支持 Windows 10 1809 或更高版本的 Windows SDK 中的 C++/WinRT 头文件，以及 C++20 编译器。

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## 使用

运行 `build/automuter.exe`，点击系统托盘图标打开菜单，菜单顶部显示构建版本号。

程序会监听默认播放设备的切换。锁屏期间切入的设备会自动静音，并且每 5 秒检查当前默认设备的静音状态，必要时重新静音。程序在本次运行中记录被 automuter 静音的设备，解锁后重新切回这些设备时，若开启自动解除静音，则恢复其声音。

- **自动解除静音** — 解锁会话或切回已被自动静音的设备时自动解除静音。
- **自启动** — 切换登录时自动启动的状态，勾选表示已注册自启动。
- **隐藏托盘** — 隐藏图标，程序继续在后台运行。
- **语言** — 切换英语、简体中文或繁体中文。
- **退出 automuter** — 结束程序。

自启动通过当前用户 Startup 文件夹（`shell:startup`）中的 `windows-automuter.lnk` 管理。启用时，每次启动程序都会刷新快捷方式。快捷方式使用 Windows PowerShell 启动程序，在可执行文件缺失时自动删除自身。

### 实验性媒体占位会话

锁屏时通过 GSMTC 暂停当前正在播放的媒体会话，并发布临时 SMTC 会话。解锁时移除占位会话，并尝试恢复本次由程序暂停的媒体会话。媒体界面最终显示哪个会话由 Windows 决定。

## 配置文件

首次运行时自动创建 `%USERPROFILE%\windows-automuter.ini`，默认配置如下。

```ini
[automuter]
Language=en
TrayVisible=1
AutoUnmute=1
AutoStartup=1
```

| 键 | 取值 |
| --- | --- |
| `Language` | `en`（英语）、`zh-Hans`（简体中文）、`zh-Hant`（繁体中文） |
| `TrayVisible` | `1` 显示托盘图标，`0` 隐藏图标 |
| `AutoUnmute` | `1` 解锁或切回被 automuter 静音的设备时自动解除静音，`0` 手动解除静音 |
| `AutoStartup` | `1` 启用自启动，`0` 禁用自启动 |

通过托盘菜单更改的设置立即生效并自动保存。若要恢复隐藏的托盘图标，可通过任务管理器结束 `automuter.exe`，将 `TrayVisible` 改为 `1` 后重新运行程序。

### 可选 SMTC 元数据

可在 `[SMTC]` 中设置下次占位会话的媒体信息。区段及所有键均为可选且大小写不敏感。

```ini
[SMTC]
title=sample track
subtitle=sample track
artist=unknown artists
album_title=sample track
album_artist=unknown artists
album_track_count=1
genres=
playback_type=music
track_number=1
thumbnail=
```

- `genres` 使用半角分号分隔，例如 `pop;modern;edm`。
- `playback_type` 支持 `unknown`（0）、`music`（1）、`video`（2）、`image`（3），默认为 `music`。音乐支持标题、艺术家、专辑字段、曲目编号和流派，视频支持标题、副标题和流派，图像支持标题和副标题。Unknown 会发布无类型专属元数据的会话。
- `thumbnail` 为可选的本地图片路径，例如 `C:\Users\Administrator\Desktop\thumb.png`。路径缺失或无效时省略缩略图。

使用 UTF-8 或 UTF-16 编码的配置文件可以填写 Unicode 媒体信息。
