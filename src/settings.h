#pragma once

#include "i18n.h"
#include <cstdint>
#include <string>
#include <vector>

enum class SmtcPlaybackType {
    unknown,
    music,
    video,
    image
};

struct SmtcSettings {
    std::wstring title = L"sample track";
    std::wstring subtitle = L"sample track";
    std::wstring artist = L"unknown artists";
    std::wstring albumTitle = L"sample track";
    std::wstring albumArtist = L"unknown artists";
    uint32_t albumTrackCount = 1;
    std::vector<std::wstring> genres;
    SmtcPlaybackType playbackType = SmtcPlaybackType::music;
    uint32_t trackNumber = 1;
    std::wstring thumbnail;
};

SmtcSettings loadSmtcSettings();

void loadLanguageSetting();
Language getLanguage();
bool saveLanguageSetting(Language language);
bool loadTrayVisibility();
bool saveTrayVisibility(bool visible);
void loadAutoUnmuteSetting();
bool isAutoUnmuteEnabled();
bool saveAutoUnmuteSetting(bool enabled);
void loadAutoStartupSetting();
bool isStartupRegistered();
bool setStartupEnabled(bool enabled);
