#include <windows.h>
#include <wtsapi32.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>

#include "settings.h"
#include "tray.h"

namespace {

constexpr wchar_t windowClassName[] = L"WindowsAutomuter";

HRESULT setDefaultOutputMute(bool muted)
{
    IMMDeviceEnumerator* enumerator = nullptr;
    HRESULT result = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr,
                                      CLSCTX_ALL, IID_PPV_ARGS(&enumerator));
    if (FAILED(result)) {
        return result;
    }

    IMMDevice* device = nullptr;
    result = enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &device);
    enumerator->Release();
    if (FAILED(result)) {
        return result;
    }

    IAudioEndpointVolume* volume = nullptr;
    result = device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL,
                              nullptr, reinterpret_cast<void**>(&volume));
    device->Release();
    if (FAILED(result)) {
        return result;
    }

    result = volume->SetMute(muted ? TRUE : FALSE, nullptr);
    volume->Release();
    return result;
}

void setOutputMute(bool muted)
{
    if (FAILED(setDefaultOutputMute(muted))) {
        OutputDebugStringW(muted ? L"windows-automuter: failed to mute default output.\n"
                                 : L"windows-automuter: failed to unmute default output.\n");
    }
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (handleTrayMessage(window, message, wParam, lParam)) {
        return 0;
    }

    switch (message) {
    case WM_CREATE:
        return WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION) ? 0 : -1;

    case WM_WTSSESSION_CHANGE:
        if (wParam == WTS_SESSION_LOCK) {
            setOutputMute(true);
        } else if (wParam == WTS_SESSION_UNLOCK && isAutoUnmuteEnabled()) {
            setOutputMute(false);
        }
        return 0;

    case WM_POWERBROADCAST:
        if (wParam == PBT_APMSUSPEND) {
            setOutputMute(true);
            return TRUE;
        }
        break;

    case WM_DESTROY:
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
