#include "settings.h"

#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <strsafe.h>
#include <cwchar>
#include <limits>
#include <string_view>

namespace {

using Path = wchar_t[32768];
constexpr wchar_t configSection[] = L"automuter";

struct ConfigEntry {
    const wchar_t* key;
    const wchar_t* legacySection;
    const wchar_t* legacyKey;
    const wchar_t* defaultValue;
};

constexpr ConfigEntry languageSetting{L"Language", L"General", L"Language", L"en"};
constexpr ConfigEntry traySetting{L"TrayVisible", L"Tray", L"Visible", L"1"};
constexpr ConfigEntry unmuteSetting{L"AutoUnmute", L"Audio", L"AutoUnmute", L"1"};
constexpr ConfigEntry startupSetting{L"AutoStartup", L"Startup", L"AutoStartup", L"1"};

bool autoUnmuteEnabled = true;
Language currentLanguage = Language::english;

bool knownFolderFile(REFKNOWNFOLDERID folder, const wchar_t* filename,
                     Path& path, DWORD flags = 0)
{
    PWSTR folderPath = nullptr;
    HRESULT result = SHGetKnownFolderPath(folder, flags, nullptr, &folderPath);
    if (SUCCEEDED(result)) {
        result = StringCchCopyW(path, ARRAYSIZE(path), folderPath);
        if (SUCCEEDED(result)) {
            result = StringCchCatW(path, ARRAYSIZE(path), L"\\");
        }
        if (SUCCEEDED(result)) {
            result = StringCchCatW(path, ARRAYSIZE(path), filename);
        }
    }
    CoTaskMemFree(folderPath);
    return SUCCEEDED(result);
}

bool configPath(Path& path)
{
    return knownFolderFile(FOLDERID_Profile, L"windows-automuter.ini", path);
}

std::wstring readSmtcIni(const wchar_t* path)
{
    // Media metadata can contain Unicode text in UTF-8 and UTF-16 INI files.
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return {};
    }
    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(file, &fileSize) || fileSize.QuadPart <= 0 ||
        fileSize.QuadPart > std::numeric_limits<int>::max()) {
        CloseHandle(file);
        return {};
    }
    std::string contents(static_cast<size_t>(fileSize.QuadPart), '\0');
    DWORD bytesRead = 0;
    const BOOL read = ReadFile(file, contents.data(), static_cast<DWORD>(contents.size()), &bytesRead, nullptr);
    CloseHandle(file);
    if (!read) {
        return {};
    }
    contents.resize(bytesRead);
    std::string_view bytes = contents;
    if (bytes.starts_with("\xff\xfe") || bytes.starts_with("\xfe\xff")) {
        const bool littleEndian = bytes.starts_with("\xff\xfe");
        bytes.remove_prefix(2);
        std::wstring text;
        text.reserve(bytes.size() / 2);
        for (size_t index = 0; index + 1 < bytes.size(); index += 2) {
            const auto first = static_cast<unsigned char>(bytes[index]);
            const auto second = static_cast<unsigned char>(bytes[index + 1]);
            text.push_back(static_cast<wchar_t>(littleEndian ? first | (second << 8) : (first << 8) | second));
        }
        return text;
    }

    if (bytes.starts_with("\xef\xbb\xbf")) {
        bytes.remove_prefix(3);
    }
    if (bytes.empty()) {
        return {};
    }
    const auto size = static_cast<int>(bytes.size());
    UINT codePage = CP_UTF8;
    int length = MultiByteToWideChar(codePage, MB_ERR_INVALID_CHARS, bytes.data(), size, nullptr, 0);
    if (length == 0) {
        codePage = CP_ACP;
        length = MultiByteToWideChar(codePage, 0, bytes.data(), size, nullptr, 0);
    }
    if (length == 0) {
        return {};
    }
    std::wstring text(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(codePage, 0, bytes.data(), size, text.data(), length);
    return text;
}

std::wstring_view trim(std::wstring_view value)
{
    constexpr std::wstring_view whitespace = L" \t\r\n";
    const size_t first = value.find_first_not_of(whitespace);
    if (first == std::wstring_view::npos) {
        return {};
    }
    return value.substr(first, value.find_last_not_of(whitespace) - first + 1);
}

bool equalsInsensitive(std::wstring_view first, std::wstring_view second)
{
    return first.size() == second.size() && _wcsnicmp(first.data(), second.data(), first.size()) == 0;
}

uint32_t parseTrackNumber(std::wstring_view value)
{
    uint32_t number = 0;
    if (value.empty()) {
        return 1;
    }
    for (const wchar_t character : value) {
        if (character < L'0' || character > L'9') {
            return 1;
        }
        const auto digit = static_cast<uint32_t>(character - L'0');
        if (number > (std::numeric_limits<uint32_t>::max() - digit) / 10) {
            return 1;
        }
        number = number * 10 + digit;
    }
    return number;
}

SmtcPlaybackType parsePlaybackType(std::wstring_view value)
{
    if (equalsInsensitive(value, L"unknown") || value == L"0") {
        return SmtcPlaybackType::unknown;
    }
    if (equalsInsensitive(value, L"video") || value == L"2") {
        return SmtcPlaybackType::video;
    }
    if (equalsInsensitive(value, L"image") || value == L"3") {
        return SmtcPlaybackType::image;
    }
    return SmtcPlaybackType::music;
}

std::vector<std::wstring> parseGenres(std::wstring_view value)
{
    std::vector<std::wstring> genres;
    while (!value.empty()) {
        const size_t separator = value.find(L';');
        const auto genre = trim(value.substr(0, separator));
        if (!genre.empty()) {
            genres.emplace_back(genre);
        }
        value.remove_prefix(separator == std::wstring_view::npos ? value.size() : separator + 1);
    }
    return genres;
}

void applySmtcSetting(SmtcSettings& settings, std::wstring_view key, std::wstring_view value)
{
    struct TextField {
        const wchar_t* key;
        std::wstring SmtcSettings::*member;
    };
    constexpr TextField textFields[] = {
        {L"title", &SmtcSettings::title},
        {L"subtitle", &SmtcSettings::subtitle},
        {L"artist", &SmtcSettings::artist},
        {L"album_title", &SmtcSettings::albumTitle},
        {L"album_artist", &SmtcSettings::albumArtist},
        {L"thumbnail", &SmtcSettings::thumbnail}
    };
    for (const auto& field : textFields) {
        if (equalsInsensitive(key, field.key)) {
            settings.*(field.member) = value;
            return;
        }
    }
    if (equalsInsensitive(key, L"album_track_count")) {
        settings.albumTrackCount = parseTrackNumber(trim(value));
    } else if (equalsInsensitive(key, L"track_number")) {
        settings.trackNumber = parseTrackNumber(trim(value));
    } else if (equalsInsensitive(key, L"genres")) {
        settings.genres = parseGenres(value);
    } else if (equalsInsensitive(key, L"playback_type")) {
        settings.playbackType = parsePlaybackType(trim(value));
    }
}

SmtcSettings parseSmtcSettings(std::wstring_view contents)
{
    SmtcSettings settings;
    bool inSmtcSection = false;
    while (!contents.empty()) {
        const size_t end = contents.find(L'\n');
        const auto line = trim(contents.substr(0, end));
        contents.remove_prefix(end == std::wstring_view::npos ? contents.size() : end + 1);
        if (line.empty() || line.front() == L';' || line.front() == L'#') {
            continue;
        }
        if (line.front() == L'[') {
            const size_t close = line.find(L']');
            inSmtcSection = close != std::wstring_view::npos &&
                            equalsInsensitive(trim(line.substr(1, close - 1)), L"SMTC");
            continue;
        }
        const size_t equals = line.find(L'=');
        if (!inSmtcSection || equals == std::wstring_view::npos) {
            continue;
        }
        const auto key = trim(line.substr(0, equals));
        auto value = trim(line.substr(equals + 1));
        if (value.size() >= 2 && (value.front() == L'\'' || value.front() == L'"') && value.back() == value.front()) {
            value = value.substr(1, value.size() - 2);
        }
        applySmtcSetting(settings, key, value);
    }
    return settings;
}

void loadSetting(const ConfigEntry& entry, wchar_t* value, DWORD capacity)
{
    Path path;
    if (!configPath(path)) {
        StringCchCopyW(value, capacity, entry.defaultValue);
        return;
    }

    GetPrivateProfileStringW(configSection, entry.key, L"", value, capacity, path);
    if (value[0] == L'\0') {
        GetPrivateProfileStringW(entry.legacySection, entry.legacyKey, entry.defaultValue,
                                 value, capacity, path);
        if (value[0] == L'\0') {
            StringCchCopyW(value, capacity, entry.defaultValue);
        }
        if (!WritePrivateProfileStringW(configSection, entry.key, value, path)) {
            OutputDebugStringW(L"windows-automuter: failed to initialize configuration.\n");
            return;
        }
    }

    // Only remove legacy data once the replacement value has been saved.
    wchar_t legacyContents[32]{};
    if (GetPrivateProfileSectionW(entry.legacySection, legacyContents, ARRAYSIZE(legacyContents), path) != 0 &&
        WritePrivateProfileStringW(entry.legacySection, entry.legacyKey, nullptr, path) &&
        GetPrivateProfileSectionW(entry.legacySection, legacyContents, ARRAYSIZE(legacyContents), path) == 0) {
        WritePrivateProfileStringW(entry.legacySection, nullptr, nullptr, path);
    }
}

bool loadEnabledSetting(const ConfigEntry& entry)
{
    wchar_t value[16]{};
    loadSetting(entry, value, ARRAYSIZE(value));
    return !(value[0] == L'0' && value[1] == L'\0');
}

bool saveSetting(const ConfigEntry& entry, const wchar_t* value)
{
    Path path;
    return configPath(path) && WritePrivateProfileStringW(configSection, entry.key, value, path);
}

bool saveEnabledSetting(const ConfigEntry& entry, bool enabled)
{
    return saveSetting(entry, enabled ? L"1" : L"0");
}

bool startupPath(Path& path, DWORD flags = KF_FLAG_DONT_VERIFY)
{
    return knownFolderFile(FOLDERID_Startup, L"windows-automuter.lnk", path, flags);
}

bool removeStartupShortcut(const wchar_t* path)
{
    if (DeleteFileW(path)) {
        return true;
    }

    const DWORD error = GetLastError();
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

bool quotePowerShellPath(const wchar_t* path, Path& quoted)
{
    size_t index = 0;
    quoted[index++] = L'\'';
    for (const wchar_t* character = path; *character; ++character) {
        // PowerShell treats typographic single quotes as string delimiters too.
        const bool isQuote = *character == L'\'' || *character == L'\u2018' ||
                             *character == L'\u2019' || *character == L'\u201a' ||
                             *character == L'\u201b';
        if (index + (isQuote ? 2 : 1) + 2 > ARRAYSIZE(quoted)) {
            return false;
        }
        if (isQuote) {
            quoted[index++] = *character;
        }
        quoted[index++] = *character;
    }
    quoted[index++] = L'\'';
    quoted[index] = L'\0';
    return true;
}

bool createStartupShortcut(const wchar_t* shortcutPath, const wchar_t* executable)
{
    Path systemDirectory;
    const UINT length = GetSystemDirectoryW(systemDirectory, ARRAYSIZE(systemDirectory));
    if (length == 0 || length >= ARRAYSIZE(systemDirectory)) {
        return false;
    }

    Path powershell;
    if (FAILED(StringCchPrintfW(powershell, ARRAYSIZE(powershell),
                                L"%ls\\WindowsPowerShell\\v1.0\\powershell.exe", systemDirectory))) {
        return false;
    }

    Path quotedExecutable;
    Path quotedShortcut;
    if (!quotePowerShellPath(executable, quotedExecutable) ||
        !quotePowerShellPath(shortcutPath, quotedShortcut)) {
        return false;
    }

    Path arguments;
    if (FAILED(StringCchPrintfW(arguments, ARRAYSIZE(arguments),
            L"-NoLogo -NoProfile -NonInteractive -WindowStyle Hidden -Command \""
            L"$exe=%ls;$link=%ls;"
            L"if (Test-Path -LiteralPath $exe -PathType Leaf) {"
            L"Start-Process -FilePath $exe -ErrorAction SilentlyContinue"
            L"} else {Remove-Item -LiteralPath $link -ErrorAction SilentlyContinue}\"",
            quotedExecutable, quotedShortcut))) {
        return false;
    }

    IShellLinkW* link = nullptr;
    HRESULT result = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(&link));
    if (FAILED(result)) {
        return false;
    }

    result = link->SetPath(powershell);
    if (SUCCEEDED(result)) {
        result = link->SetArguments(arguments);
    }
    if (SUCCEEDED(result)) {
        result = link->SetWorkingDirectory(systemDirectory);
    }
    if (SUCCEEDED(result)) {
        result = link->SetShowCmd(SW_SHOWMINNOACTIVE);
    }

    IPersistFile* file = nullptr;
    if (SUCCEEDED(result)) {
        result = link->QueryInterface(IID_PPV_ARGS(&file));
    }
    if (SUCCEEDED(result)) {
        if (removeStartupShortcut(shortcutPath)) {
            result = file->Save(shortcutPath, TRUE);
        } else {
            result = E_FAIL;
        }
        file->Release();
    }

    link->Release();
    return SUCCEEDED(result);
}

bool synchronizeStartupShortcut(bool enabled)
{
    Path path;
    if (!startupPath(path, enabled ? KF_FLAG_CREATE : KF_FLAG_DONT_VERIFY)) {
        return false;
    }

    if (!enabled) {
        return removeStartupShortcut(path);
    }

    Path executable;
    const DWORD length = GetModuleFileNameW(nullptr, executable, ARRAYSIZE(executable));
    return length != 0 && length < ARRAYSIZE(executable) && createStartupShortcut(path, executable);
}

} // namespace

SmtcSettings loadSmtcSettings()
{
    Path path;
    return configPath(path) ? parseSmtcSettings(readSmtcIni(path)) : SmtcSettings{};
}

void loadLanguageSetting()
{
    wchar_t value[32]{};
    loadSetting(languageSetting, value, ARRAYSIZE(value));
    currentLanguage = languageFromCode(value);
    const wchar_t* code = getTranslation(currentLanguage).code;
    if (wcscmp(value, code) != 0 && !saveSetting(languageSetting, code)) {
        OutputDebugStringW(L"windows-automuter: failed to initialize language setting.\n");
    }
}

Language getLanguage()
{
    return currentLanguage;
}

bool saveLanguageSetting(Language language)
{
    if (!saveSetting(languageSetting, getTranslation(language).code)) {
        return false;
    }

    currentLanguage = language;
    return true;
}

bool loadTrayVisibility()
{
    return loadEnabledSetting(traySetting);
}

bool saveTrayVisibility(bool visible)
{
    return saveEnabledSetting(traySetting, visible);
}

void loadAutoUnmuteSetting()
{
    autoUnmuteEnabled = loadEnabledSetting(unmuteSetting);
}

bool isAutoUnmuteEnabled()
{
    return autoUnmuteEnabled;
}

bool saveAutoUnmuteSetting(bool enabled)
{
    if (!saveEnabledSetting(unmuteSetting, enabled)) {
        return false;
    }

    autoUnmuteEnabled = enabled;
    return true;
}

void loadAutoStartupSetting()
{
    const bool enabled = loadEnabledSetting(startupSetting);
    if (!synchronizeStartupShortcut(enabled)) {
        OutputDebugStringW(L"windows-automuter: failed to synchronize startup shortcut.\n");
    }
}

bool isStartupRegistered()
{
    Path path;
    if (!startupPath(path)) {
        return false;
    }

    const DWORD attributes = GetFileAttributesW(path);
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool setStartupEnabled(bool enabled)
{
    if (!saveEnabledSetting(startupSetting, enabled)) {
        return false;
    }

    return synchronizeStartupShortcut(enabled);
}
