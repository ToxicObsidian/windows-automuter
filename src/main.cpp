#include <windows.h>
#include <wtsapi32.h>

#include "audio.h"
#include "pseudo_smtc.h"
#include "settings.h"
#include "tray.h"

namespace {

constexpr wchar_t windowClassName[] = L"WindowsAutomuter";

bool isCurrentSessionLocked()
{
    LPWSTR buffer = nullptr;
    DWORD bytes = 0;
    if (!WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION,
                                     WTSSessionInfoEx, &buffer, &bytes)) {
        return false;
    }

    const auto* info = reinterpret_cast<const WTSINFOEXW*>(buffer);
    const bool locked = buffer && bytes >= sizeof(WTSINFOEXW) && info->Level == 1 &&
                        info->Data.WTSInfoExLevel1.SessionFlags == WTS_SESSIONSTATE_LOCK;
    WTSFreeMemory(buffer);
    return locked;
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (handleTrayMessage(window, message, wParam, lParam) || handleAudioMessage(window, message, wParam) ||
        handlePseudoSmtcMessage(window, message, wParam)) {
        return 0;
    }

    switch (message) {
    case WM_CREATE:
        return WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION) ? 0 : -1;

    case WM_WTSSESSION_CHANGE:
        if (wParam == WTS_SESSION_LOCK) {
            onSessionLock(window);
            lockPseudoSmtc(window);
        } else if (wParam == WTS_SESSION_UNLOCK) {
            onSessionUnlock(window);
            unlockPseudoSmtc(window);
        }
        return 0;

    case WM_POWERBROADCAST:
        if (wParam == PBT_APMSUSPEND) {
            onSystemSuspend();
            return TRUE;
        }
        if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND) {
            onSystemResume();
            return TRUE;
        }
        break;

    case WM_DESTROY:
        stopPseudoSmtc(window);
        stopAudio(window);
        removeTray(window);
        WTSUnRegisterSessionNotification(window);
        PostQuitMessage(0);
        return 0;

    case WM_ENDSESSION:
        if (wParam) {
            DestroyWindow(window);
        }
        return 0;
    }

    return DefWindowProcW(window, message, wParam, lParam);
}

int run(HINSTANCE instance)
{
    loadLanguageSetting();
    loadAutoUnmuteSetting();

    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = windowProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = windowClassName;
    if (!RegisterClassW(&windowClass)) {
        return 1;
    }

    HWND window = CreateWindowExW(0, windowClassName, L"windows-automuter",
                                  WS_OVERLAPPED, 0, 0, 0, 0, nullptr,
                                  nullptr, instance, nullptr);
    if (!window) {
        return 1;
    }

    const bool locked = isCurrentSessionLocked();
    initializeAudio(window, locked);
    initializePseudoSmtc(window, locked);
    loadAutoStartupSetting();
    initializeTray(window);

    MSG message{};
    BOOL result;
    while ((result = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    if (result == -1) {
        DestroyWindow(window);
        return 1;
    }
    return static_cast<int>(message.wParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\windows-automuter");
    if (!mutex) {
        return 1;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        return 0;
    }

    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        CloseHandle(mutex);
        return 1;
    }

    const int result = run(instance);
    CoUninitialize();
    CloseHandle(mutex);
    return result;
}
