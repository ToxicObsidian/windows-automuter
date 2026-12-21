#include "i18n.h"

#include <cwchar>

namespace {

constexpr Translation english{
    L"en",
    L"English",
    L"Language",
    L"Auto unmute",
    L"Autostart",
    L"Hide tray icon",
    L"Exit automuter",
    L"Could not save the setting. The tray icon will remain visible.",
    L"Could not save the autostart setting or update the current user's startup shortcut.",
    L"Could not save the auto unmute setting.",
    L"Could not save the language setting."
};

constexpr Translation simplifiedChinese{
    L"zh-Hans",
    L"简体中文",
    L"语言",
    L"自动解除静音",
    L"自启动",
    L"隐藏托盘",
    L"退出 automuter",
    L"无法保存配置，托盘仍会显示。",
    L"无法保存自启动设置或更新当前用户的自启动快捷方式。",
    L"无法保存自动解除静音设置。",
    L"无法保存语言设置。"
};

constexpr Translation traditionalChinese{
    L"zh-Hant",
    L"繁體中文",
    L"語言",
    L"自動解除靜音",
    L"自動啟動",
    L"隱藏系統匣圖示",
    L"結束 automuter",
    L"無法儲存設定，系統匣圖示仍會顯示。",
    L"無法儲存自動啟動設定或更新目前使用者的啟動捷徑。",
    L"無法儲存自動解除靜音設定。",
    L"無法儲存語言設定。"
};

} // namespace

const Translation& getTranslation(Language language)
{
    switch (language) {
    case Language::simplifiedChinese:
        return simplifiedChinese;
    case Language::traditionalChinese:
        return traditionalChinese;
    default:
        return english;
    }
}

Language languageFromCode(const wchar_t* code)
{
    for (Language language : supportedLanguages) {
        if (_wcsicmp(code, getTranslation(language).code) == 0) {
            return language;
        }
    }
    return Language::english;
}
