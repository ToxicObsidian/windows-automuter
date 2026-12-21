# windows-automuter

一个轻量的 Windows 后台工具，在用户锁屏或电脑睡眠时自动静音当前默认播放设备。

## 构建

使用 CMake 和 MinGW-w64（确保工具在 `PATH` 中可调用）。

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## 使用

运行 `build/windows-automuter.exe`，程序将在后台监听当前会话锁屏和系统睡眠的事件，触发时获取默认播放设备并静音。解锁或唤醒后保持静音，可手动恢复声音。

可通过任务管理器结束 `windows-automuter.exe` 进程。
