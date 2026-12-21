#include <windows.h>
#include <wtsapi32.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>

namespace {

constexpr wchar_t windowClassName[] = L"WindowsAutomuter";

HRESULT muteDefaultOutput()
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

    result = volume->SetMute(TRUE, nullptr);
    volume->Release();
    return result;
}

void muteOutput()
{
    if (FAILED(muteDefaultOutput())) {
        OutputDebugStringW(L"windows-automuter: failed to mute default output.\n");
    }
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_CREATE:
        return WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION) ? 0 : -1;

    case WM_WTSSESSION_CHANGE:
        if (wParam == WTS_SESSION_LOCK) {
            muteOutput();
        }
        return 0;

    case WM_POWERBROADCAST:
        if (wParam == PBT_APMSUSPEND) {
            muteOutput();
            return TRUE;
        }
        break;

    case WM_DESTROY:
        WTSUnRegisterSessionNotification(window);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(window, message, wParam, lParam);
}

int run(HINSTANCE instance)
{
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
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        return 1;
    }

    const int result = run(instance);
    CoUninitialize();
    return result;
}
