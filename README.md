# windows-automuter

[简体中文](README-zh.md)

A lightweight Windows background utility that automatically mutes the default playback device when the user locks the session or the computer enters sleep. It can automatically unmute the device when the session is unlocked.

## Supported Windows versions

- Windows 10 (x64)
- Windows 11 (x64)

The application uses the Universal CRT included with these versions of Windows. See [Microsoft's Universal CRT deployment documentation](https://learn.microsoft.com/en-us/cpp/windows/universal-crt-deployment).

## Build

Use CMake, Git, and MinGW-w64, with all three available in `PATH`. Media control requires the C++/WinRT headers from a Windows SDK supporting Windows 10 version 1809 or later and a C++20 compiler.

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## Usage

Run `build/automuter.exe`. Click its system tray icon to access the menu, which displays the build version at the top.

The application monitors changes to the default playback device. Devices selected while the session is locked are muted automatically. During a lock, the application also checks the default device every five seconds and mutes it again if necessary. During the same application session, switching back to a device muted by automuter restores its sound if the Windows session is unlocked and **Auto unmute** is enabled.

- **Auto unmute** — Automatically unmute the default playback device on session unlock and when returning to an automatically muted device.
- **Autostart** — Toggle automatic startup at sign-in. A checkmark indicates that startup is registered.
- **Hide tray icon** — Hide the icon while the application continues running in the background.
- **Language** — Switch between English, Simplified Chinese, and Traditional Chinese.
- **Exit automuter** — Stop the application.

Autostart is managed through `windows-automuter.lnk` in the current user's Startup folder (`shell:startup`). When enabled, the shortcut is refreshed each time the application starts. It uses Windows PowerShell to launch the executable and automatically removes itself if the executable is missing.

### Experimental media placeholder

On session lock, the application pauses the current playing GSMTC session and advertises a temporary SMTC session. On unlock, it removes the placeholder and attempts to resume the media session it paused. Windows controls which media session is displayed in its media UI.

## Configuration

The application creates `%USERPROFILE%\windows-automuter.ini` on first launch with these defaults.

```ini
[automuter]
Language=en
TrayVisible=1
AutoUnmute=1
AutoStartup=1
```

| Key | Values |
| --- | --- |
| `Language` | `en` (English), `zh-Hans` (Simplified Chinese), `zh-Hant` (Traditional Chinese) |
| `TrayVisible` | `1` show the tray icon, `0` hide it |
| `AutoUnmute` | `1` automatically unmute on unlock or when returning to a device muted by automuter, `0` unmute manually |
| `AutoStartup` | `1` enable autostart, `0` disable it |

Changes made through the tray menu take effect immediately and are saved automatically. To restore a hidden tray icon, exit `automuter.exe` using Task Manager, set `TrayVisible=1`, and restart the application.

### Optional SMTC metadata

Add any of these settings under `[SMTC]` to customize the next placeholder. The section and all its keys are optional and case-insensitive.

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

- `genres` is a semicolon-separated list, for example `pop;modern;edm`.
- `playback_type` accepts `unknown` (0), `music` (1), `video` (2), or `image` (3). The default is `music`. Music supports title, artist, album fields, track number, and genres. Video supports title, subtitle, and genres. Image supports title and subtitle. Unknown publishes a session without type-specific metadata.
- `thumbnail` is an optional local image path, for example `C:\Users\Administrator\Desktop\thumb.png`. A missing or invalid path leaves the thumbnail unset.

UTF-8 and UTF-16 configuration files support Unicode media metadata.
