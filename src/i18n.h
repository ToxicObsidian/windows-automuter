#pragma once

enum class Language {
    english,
    simplifiedChinese,
    traditionalChinese
};

inline constexpr Language supportedLanguages[] = {
    Language::english,
    Language::simplifiedChinese,
    Language::traditionalChinese
};

struct Translation {
    const wchar_t* code;
    const wchar_t* languageName;
    const wchar_t* languageMenu;
    const wchar_t* autoUnmute;
    const wchar_t* autoStartup;
    const wchar_t* hideTray;
    const wchar_t* exit;
    const wchar_t* hideTrayError;
    const wchar_t* startupError;
    const wchar_t* autoUnmuteError;
    const wchar_t* languageError;
};

const Translation& getTranslation(Language language);
Language languageFromCode(const wchar_t* code);
