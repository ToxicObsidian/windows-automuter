#include "audio.h"
#include "settings.h"

#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <algorithm>
#include <new>
#include <string>
#include <vector>

namespace {

constexpr UINT defaultDeviceChangedMessage = WM_APP + 2;
constexpr UINT_PTR notificationRetryTimer = 2;
constexpr UINT_PTR lockedMuteCheckTimer = 3;
constexpr UINT lockedMuteCheckIntervalMs = 5000;

class EndpointNotificationClient final : public IMMNotificationClient {
public:
    explicit EndpointNotificationClient(HWND window) : window_(window) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override
    {
        if (!object) {
            return E_POINTER;
        }
        *object = nullptr;
        if (!IsEqualIID(iid, IID_IUnknown) && !IsEqualIID(iid, __uuidof(IMMNotificationClient))) {
            return E_NOINTERFACE;
        }
        *object = static_cast<IMMNotificationClient*>(this);
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override
    {
        return static_cast<ULONG>(InterlockedIncrement(&references_));
    }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG remaining = static_cast<ULONG>(InterlockedDecrement(&references_));
        if (remaining == 0) {
            delete this;
        }
        return remaining;
    }

    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override
    {
        if (flow == eRender && role == eMultimedia) {
            // Re-query the active endpoint on the window thread, even when changes arrive rapidly.
            PostMessageW(window_, defaultDeviceChangedMessage, 0, 0);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }

private:
    HWND window_;
    LONG references_ = 1;
};

enum class OutputUpdate {
    observe,
    mute,
    unmute,
    deviceChanged
};

IMMDeviceEnumerator* enumerator = nullptr;
EndpointNotificationClient* notificationClient = nullptr;
bool sessionLocked = false;
bool systemSuspending = false;
std::wstring currentDeviceId;
std::vector<std::wstring> mutedDevices;

bool ensureEnumerator()
{
    if (enumerator) {
        return true;
    }
    return SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr,
                                      CLSCTX_ALL, IID_PPV_ARGS(&enumerator)));
}

HRESULT setEndpointMute(IMMDevice* device, bool muted)
{
    IAudioEndpointVolume* volume = nullptr;
    HRESULT result = device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL,
                                      nullptr, reinterpret_cast<void**>(&volume));
    if (SUCCEEDED(result)) {
        BOOL alreadyMuted = FALSE;
        if (muted && SUCCEEDED(volume->GetMute(&alreadyMuted)) && alreadyMuted) {
            result = S_FALSE;
        } else {
            result = volume->SetMute(muted ? TRUE : FALSE, nullptr);
        }
        volume->Release();
    }
    return result;
}

void updateCurrentOutput(OutputUpdate update)
{
    IMMDevice* device = nullptr;
    if (!ensureEnumerator() || FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &device))) {
        currentDeviceId.clear();
        return;
    }

    LPWSTR id = nullptr;
    if (SUCCEEDED(device->GetId(&id)) && id) {
        currentDeviceId = id;
    } else {
        currentDeviceId.clear();
    }
    CoTaskMemFree(id);

    const auto remembered = std::find(mutedDevices.begin(), mutedDevices.end(), currentDeviceId);
    if (update == OutputUpdate::deviceChanged) {
        if (sessionLocked || systemSuspending) {
            update = OutputUpdate::mute;
        } else if (remembered != mutedDevices.end() && isAutoUnmuteEnabled()) {
            update = OutputUpdate::unmute;
        } else {
            update = OutputUpdate::observe;
        }
    }

    if (update != OutputUpdate::observe) {
        const bool muted = update == OutputUpdate::mute;
        if (SUCCEEDED(setEndpointMute(device, muted))) {
            if (muted && !currentDeviceId.empty() && remembered == mutedDevices.end()) {
                mutedDevices.push_back(currentDeviceId);
            } else if (!muted && remembered != mutedDevices.end()) {
                mutedDevices.erase(remembered);
            }
        } else {
            OutputDebugStringW(muted ? L"windows-automuter: failed to mute default output.\n"
                                     : L"windows-automuter: failed to unmute default output.\n");
        }
    }
    device->Release();
}

bool registerDeviceNotifications(HWND window)
{
    if (notificationClient) {
        return true;
    }
    if (!ensureEnumerator()) {
        return false;
    }

    auto* client = new (std::nothrow) EndpointNotificationClient(window);
    if (!client) {
        return false;
    }
    if (FAILED(enumerator->RegisterEndpointNotificationCallback(client))) {
        client->Release();
        enumerator->Release();
        enumerator = nullptr;
        return false;
    }

    notificationClient = client;
    return true;
}

} // namespace

void initializeAudio(HWND window, bool locked)
{
    sessionLocked = locked;
    if (!registerDeviceNotifications(window)) {
        OutputDebugStringW(L"windows-automuter: failed to register audio notifications; retrying.\n");
        SetTimer(window, notificationRetryTimer, 5000, nullptr);
    }
    if (sessionLocked) {
        onSessionLock(window);
    } else {
        updateCurrentOutput(OutputUpdate::observe);
    }
}

void stopAudio(HWND window)
{
    sessionLocked = false;
    systemSuspending = false;
    KillTimer(window, notificationRetryTimer);
    KillTimer(window, lockedMuteCheckTimer);
    if (notificationClient) {
        enumerator->UnregisterEndpointNotificationCallback(notificationClient);
    }
    if (enumerator) {
        enumerator->Release();
        enumerator = nullptr;
    }
    if (notificationClient) {
        notificationClient->Release();
        notificationClient = nullptr;
    }
    currentDeviceId.clear();
    mutedDevices.clear();
}

bool handleAudioMessage(HWND window, UINT message, WPARAM wParam)
{
    if (message == defaultDeviceChangedMessage) {
        updateCurrentOutput(OutputUpdate::deviceChanged);
        return true;
    }

    if (message == WM_TIMER && wParam == notificationRetryTimer) {
        if (registerDeviceNotifications(window)) {
            KillTimer(window, notificationRetryTimer);
            updateCurrentOutput(OutputUpdate::deviceChanged);
        }
        return true;
    }
    if (message == WM_TIMER && wParam == lockedMuteCheckTimer) {
        // KillTimer can leave a pending WM_TIMER in the message queue.
        if (sessionLocked) {
            updateCurrentOutput(OutputUpdate::mute);
        }
        return true;
    }
    return false;
}

void onSessionLock(HWND window)
{
    sessionLocked = true;
    if (!SetTimer(window, lockedMuteCheckTimer, lockedMuteCheckIntervalMs, nullptr)) {
        OutputDebugStringW(L"windows-automuter: failed to start locked mute check timer.\n");
    }
    updateCurrentOutput(OutputUpdate::mute);
}

void onSessionUnlock(HWND window)
{
    sessionLocked = false;
    systemSuspending = false;
    KillTimer(window, lockedMuteCheckTimer);
    updateCurrentOutput(isAutoUnmuteEnabled() ? OutputUpdate::unmute : OutputUpdate::observe);
}

void onSystemSuspend()
{
    systemSuspending = true;
    updateCurrentOutput(OutputUpdate::mute);
}

void onSystemResume()
{
    systemSuspending = false;
    updateCurrentOutput(sessionLocked ? OutputUpdate::mute : OutputUpdate::observe);
}
