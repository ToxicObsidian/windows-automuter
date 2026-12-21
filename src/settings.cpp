#include "settings.h"

#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <strsafe.h>
#include <cwchar>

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
