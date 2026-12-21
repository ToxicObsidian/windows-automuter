#include "tray.h"
#include "settings.h"

#include <shellapi.h>
#include <windowsx.h>

namespace {

constexpr UINT trayMessage = WM_APP + 1;
constexpr UINT trayIconId = 1;
constexpr UINT_PTR trayRetryTimer = 1;
constexpr UINT exitCommand = 1;
constexpr UINT hideCommand = 2;
constexpr UINT registerStartupCommand = 3;
constexpr UINT removeStartupCommand = 4;
constexpr UINT autoUnmuteCommand = 5;

UINT taskbarCreatedMessage = 0;
bool trayVisible = true;
bool version4 = false;

NOTIFYICONDATAW iconData(HWND window)
{
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = window;
    data.uID = trayIconId;
    return data;
}

void addTray(HWND window)
{
    NOTIFYICONDATAW data = iconData(window);
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    data.uCallbackMessage = trayMessage;
    data.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    lstrcpynW(data.szTip, L"windows-automuter", ARRAYSIZE(data.szTip));

    if (Shell_NotifyIconW(NIM_ADD, &data) || Shell_NotifyIconW(NIM_MODIFY, &data)) {
        KillTimer(window, trayRetryTimer);
        data.uVersion = NOTIFYICON_VERSION_4;
        version4 = Shell_NotifyIconW(NIM_SETVERSION, &data) != FALSE;
    } else {
        SetTimer(window, trayRetryTimer, 2000, nullptr);
    }
}

void showError(HWND window, const wchar_t* message)
{
    MessageBoxW(window, message, L"windows-automuter", MB_OK | MB_ICONERROR);
}

void showMenu(HWND window, POINT position)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) {
        return;
    }

    AppendMenuW(menu, MF_STRING | (isAutoUnmuteEnabled() ? MF_CHECKED : MF_UNCHECKED),
                autoUnmuteCommand, L"自动解除静音");

    if (isStartupEnabled()) {
        AppendMenuW(menu, MF_STRING, removeStartupCommand, L"移除自启动");
    } else {
        AppendMenuW(menu, MF_STRING, registerStartupCommand, L"注册自启动");
    }
    AppendMenuW(menu, MF_STRING, hideCommand, L"隐藏托盘");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, exitCommand, L"退出 automuter");

    SetForegroundWindow(window);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                        position.x, position.y, 0, window, nullptr);
    DestroyMenu(menu);
    PostMessageW(window, WM_NULL, 0, 0);

    switch (command) {
    case exitCommand:
        DestroyWindow(window);
        return;
    case hideCommand:
        if (saveTrayVisibility(false)) {
            trayVisible = false;
            removeTray(window);
            return;
        }
        showError(window, L"无法保存配置，托盘仍会显示。");
        break;
    case registerStartupCommand:
    case removeStartupCommand:
        if (!setStartupEnabled(command == registerStartupCommand)) {
            showError(window, L"无法保存自启动设置或更新当前用户的自启动快捷方式。");
        }
        break;
    case autoUnmuteCommand:
        if (!saveAutoUnmuteSetting(!isAutoUnmuteEnabled())) {
            showError(window, L"无法保存自动解除静音设置。");
        }
        break;
    }

    NOTIFYICONDATAW data = iconData(window);
    Shell_NotifyIconW(NIM_SETFOCUS, &data);
}

} // namespace

void initializeTray(HWND window)
{
    trayVisible = loadTrayVisibility();
    taskbarCreatedMessage = RegisterWindowMessageW(L"TaskbarCreated");
    if (trayVisible) {
        addTray(window);
    }
}

bool handleTrayMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_TIMER && wParam == trayRetryTimer) {
        if (trayVisible) {
            addTray(window);
        }
        return true;
    }

    if (taskbarCreatedMessage != 0 && message == taskbarCreatedMessage) {
        if (trayVisible) {
            addTray(window);
        }
        return true;
    }

    if (message != trayMessage) {
        return false;
    }

    if (trayVisible) {
        const UINT event = LOWORD(lParam);
        if (version4 && (event == NIN_SELECT || event == NIN_KEYSELECT)) {
            POINT position{GET_X_LPARAM(wParam), GET_Y_LPARAM(wParam)};
            showMenu(window, position);
        } else if ((version4 && event == WM_CONTEXTMENU) ||
                   (!version4 && (event == WM_RBUTTONUP || event == WM_LBUTTONUP))) {
            // Version 4 does not define coordinates in wParam for WM_CONTEXTMENU.
            POINT position{};
            if (GetCursorPos(&position)) {
                showMenu(window, position);
            }
        }
    }
    return true;
}

void removeTray(HWND window)
{
    KillTimer(window, trayRetryTimer);
    NOTIFYICONDATAW data = iconData(window);
    Shell_NotifyIconW(NIM_DELETE, &data);
}
