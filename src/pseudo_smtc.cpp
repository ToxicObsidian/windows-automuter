#include "pseudo_smtc.h"
#include "settings.h"

#include <shcore.h>
#include <systemmediatransportcontrolsinterop.h>
#include <strsafe.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <cwchar>
#include <utility>

namespace {

using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Media;
using namespace winrt::Windows::Media::Control;

constexpr UINT_PTR mediaTimer = 4;
constexpr UINT mediaPollIntervalMs = 100;

enum class MediaCommand {
    none,
    pause,
    resume
};

bool initialized = false;
bool sessionLocked = false;
bool lockPending = false;
SystemMediaTransportControls placeholder{nullptr};
GlobalSystemMediaTransportControlsSessionManager manager{nullptr};
IAsyncOperation<GlobalSystemMediaTransportControlsSessionManager> managerRequest{nullptr};
IAsyncOperation<bool> mediaRequest{nullptr};
MediaCommand pendingCommand = MediaCommand::none;
GlobalSystemMediaTransportControlsSession commandSession{nullptr};
GlobalSystemMediaTransportControlsSession pausedSession{nullptr};

void logWinrtError(const wchar_t* operation, const winrt::hresult_error& error)
{
    wchar_t message[192]{};
    StringCchPrintfW(message, ARRAYSIZE(message), L"windows-automuter: %ls failed (0x%08lx).\n",
                     operation, static_cast<unsigned long>(static_cast<int32_t>(error.code())));
    OutputDebugStringW(message);
}

void hidePlaceholder()
{
    if (!placeholder) {
        return;
    }

    try {
        placeholder.IsEnabled(false);
        placeholder.PlaybackStatus(MediaPlaybackStatus::Closed);
    } catch (const winrt::hresult_error& error) {
        logWinrtError(L"remove placeholder media", error);
    }
    placeholder = nullptr;
}

void applyPlaceholderMetadata(const SystemMediaTransportControlsDisplayUpdater& updater,
                              const SmtcSettings& settings)
{
    switch (settings.playbackType) {
    case SmtcPlaybackType::music: {
        updater.Type(MediaPlaybackType::Music);
        const auto properties = updater.MusicProperties();
        properties.Title(settings.title);
        properties.Artist(settings.artist);
        properties.AlbumTitle(settings.albumTitle);
        properties.AlbumArtist(settings.albumArtist);
        properties.AlbumTrackCount(settings.albumTrackCount);
        properties.TrackNumber(settings.trackNumber);
        const auto genres = properties.Genres();
        for (const auto& genre : settings.genres) {
            genres.Append(genre);
        }
        break;
    }
    case SmtcPlaybackType::video: {
        updater.Type(MediaPlaybackType::Video);
        const auto properties = updater.VideoProperties();
        properties.Title(settings.title);
        properties.Subtitle(settings.subtitle);
        const auto genres = properties.Genres();
        for (const auto& genre : settings.genres) {
            genres.Append(genre);
        }
        break;
    }
    case SmtcPlaybackType::image: {
        updater.Type(MediaPlaybackType::Image);
        const auto properties = updater.ImageProperties();
        properties.Title(settings.title);
        properties.Subtitle(settings.subtitle);
        break;
    }
    case SmtcPlaybackType::unknown:
        // ClearAll leaves the type unknown. Windows rejects explicitly setting Unknown.
        break;
    }
}

void applyPlaceholderThumbnail(const SystemMediaTransportControlsDisplayUpdater& updater,
                               const std::wstring& path)
{
    if (path.empty()) {
        return;
    }
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        return;
    }

    using namespace winrt::Windows::Storage;
    using namespace winrt::Windows::Storage::Streams;
    try {
        IRandomAccessStream stream{nullptr};
        winrt::check_hresult(CreateRandomAccessStreamOnFile(path.c_str(), static_cast<DWORD>(FileAccessMode::Read),
                                                            winrt::guid_of<IRandomAccessStream>(), winrt::put_abi(stream)));
        updater.Thumbnail(RandomAccessStreamReference::CreateFromStream(stream));
    } catch (const winrt::hresult_error& error) {
        logWinrtError(L"load placeholder thumbnail", error);
    }
}

void showPlaceholder(HWND window)
{
    try {
        const auto interop = winrt::get_activation_factory<SystemMediaTransportControls,
                                                         ISystemMediaTransportControlsInterop>();
        winrt::check_hresult(interop->GetForWindow(window, winrt::guid_of<SystemMediaTransportControls>(),
                                                  winrt::put_abi(placeholder)));

        auto updater = placeholder.DisplayUpdater();
        updater.ClearAll();
        const auto settings = loadSmtcSettings();
        applyPlaceholderMetadata(updater, settings);
        applyPlaceholderThumbnail(updater, settings.thumbnail);
        updater.Update();

        // Advertise an active media session so Windows can select the placeholder.
        placeholder.IsPlayEnabled(true);
        placeholder.IsPauseEnabled(true);
        placeholder.IsEnabled(true);
        placeholder.PlaybackStatus(MediaPlaybackStatus::Playing);
    } catch (const winrt::hresult_error& error) {
        logWinrtError(L"publish placeholder media", error);
        hidePlaceholder();
    }
}

bool isOwnSession(const GlobalSystemMediaTransportControlsSession& session)
{
    wchar_t executable[32768]{};
    const DWORD length = GetModuleFileNameW(nullptr, executable, ARRAYSIZE(executable));
    if (length == 0 || length >= ARRAYSIZE(executable)) {
        return false;
    }

    const wchar_t* filename = wcsrchr(executable, L'\\');
    const auto source = session.SourceAppUserModelId();
    return _wcsicmp(source.c_str(), executable) == 0 ||
           (filename && _wcsicmp(source.c_str(), filename + 1) == 0);
}

bool finishManagerRequest()
{
    if (!managerRequest) {
        return true;
    }

    try {
        if (managerRequest.Status() == AsyncStatus::Started) {
            return false;
        }
        manager = managerRequest.GetResults();
    } catch (const winrt::hresult_error& error) {
        logWinrtError(L"request media sessions", error);
        lockPending = false;
    }
    managerRequest = nullptr;
    return true;
}

bool finishMediaCommand(HWND window)
{
    if (!mediaRequest) {
        return true;
    }

    bool succeeded = false;
    try {
        if (mediaRequest.Status() == AsyncStatus::Started) {
            return false;
        }
        succeeded = mediaRequest.GetResults();
    } catch (const winrt::hresult_error& error) {
        logWinrtError(L"media playback command", error);
    }

    mediaRequest = nullptr;
    const auto command = std::exchange(pendingCommand, MediaCommand::none);
    const auto session = std::exchange(commandSession, nullptr);
    if (command == MediaCommand::pause && succeeded) {
        pausedSession = session;
        if (sessionLocked) {
            lockPending = false;
            showPlaceholder(window);
        }
    } else if (!succeeded) {
        OutputDebugStringW(L"windows-automuter: media playback command was not accepted.\n");
    }
    return true;
}

void handleLockedSession(HWND window)
{
    if (!lockPending) {
        return;
    }
    if (pausedSession) {
        lockPending = false;
        showPlaceholder(window);
        return;
    }

    if (!manager) {
        managerRequest = GlobalSystemMediaTransportControlsSessionManager::RequestAsync();
        return;
    }

    lockPending = false;
    const auto session = manager.GetCurrentSession();
    if (!session || isOwnSession(session)) {
        return;
    }

    const auto playback = session.GetPlaybackInfo();
    if (playback && playback.PlaybackStatus() == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing) {
        mediaRequest = session.TryPauseAsync();
        commandSession = session;
        pendingCommand = MediaCommand::pause;
    } else {
        showPlaceholder(window);
    }
}

void handleUnlockedSession()
{
    if (!pausedSession) {
        return;
    }

    const auto session = std::exchange(pausedSession, nullptr);
    const auto playback = session.GetPlaybackInfo();
    if (playback) {
        const auto status = playback.PlaybackStatus();
        if (status == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Closed ||
            status == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Stopped) {
            return;
        }
    }

    mediaRequest = session.TryPlayAsync();
    commandSession = session;
    pendingCommand = MediaCommand::resume;
}

void processMediaWork(HWND window)
{
    try {
        if (finishManagerRequest() && finishMediaCommand(window)) {
            if (sessionLocked) {
                handleLockedSession(window);
            } else {
                handleUnlockedSession();
            }
        }
    } catch (const winrt::hresult_error& error) {
        logWinrtError(L"process media session", error);
        lockPending = false;
    }

    // Poll only while a WinRT operation is pending, leaving the UI thread free.
    if (managerRequest || mediaRequest) {
        if (!SetTimer(window, mediaTimer, mediaPollIntervalMs, nullptr)) {
            OutputDebugStringW(L"windows-automuter: failed to start media request timer.\n");
        }
    } else {
        KillTimer(window, mediaTimer);
    }
}

} // namespace

void initializePseudoSmtc(HWND window, bool locked)
{
    try {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        initialized = true;
    } catch (const winrt::hresult_error& error) {
        logWinrtError(L"initialize Windows Runtime", error);
        return;
    }

    if (locked) {
        lockPseudoSmtc(window);
    }
}

void lockPseudoSmtc(HWND window)
{
    if (!initialized || sessionLocked) {
        return;
    }
    sessionLocked = true;
    lockPending = true;
    processMediaWork(window);
}

void unlockPseudoSmtc(HWND window)
{
    if (!initialized || !sessionLocked) {
        return;
    }
    sessionLocked = false;
    lockPending = false;
    hidePlaceholder();
    processMediaWork(window);
}

bool handlePseudoSmtcMessage(HWND window, UINT message, WPARAM wParam)
{
    if (message != WM_TIMER || wParam != mediaTimer) {
        return false;
    }
    if (initialized) {
        processMediaWork(window);
    }
    return true;
}

void stopPseudoSmtc(HWND window)
{
    if (!initialized) {
        return;
    }
    initialized = false;
    lockPending = false;
    KillTimer(window, mediaTimer);
    hidePlaceholder();

    // If the user already unlocked, finish any completed pause and issue the restore.
    if (!sessionLocked && finishMediaCommand(window)) {
        try {
            handleUnlockedSession();
        } catch (const winrt::hresult_error& error) {
            logWinrtError(L"resume media on exit", error);
        }
    }

    managerRequest = nullptr;
    mediaRequest = nullptr;
    commandSession = nullptr;
    pausedSession = nullptr;
    manager = nullptr;
    pendingCommand = MediaCommand::none;
    sessionLocked = false;
    winrt::uninit_apartment();
}
