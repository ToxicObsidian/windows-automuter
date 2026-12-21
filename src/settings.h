#pragma once

#include "i18n.h"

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
