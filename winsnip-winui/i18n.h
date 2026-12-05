// i18n.h —— 界面多语言
//
// 照 Python 版 winsnip/i18n.py（593 行）的运行时部分。词典本体在
// i18n_data.h（由脚本从 i18n.py 自动生成，268 条）。
//
// ## 设计
//
// 键是**简体中文原文**，查不到就原样返回 —— 这样未翻译的字符串退化成中文，
// 而不是显示占位符。和 Python 版同一个策略。
//
// 支持：跟随系统 / 简体中文 / 繁體中文 / English / 日本語
//
// ## 语言代码归一化
//
// Windows 的 GetUserDefaultLocaleName 返回 "zh-CN"、"zh-Hant-TW"、"en-US" 之类，
// 这里归一到 i18n.py 里那套：system / zh-Hans / zh-Hant / en / ja。
#pragma once

#include <windows.h>

#include <string>

#include "i18n_data.h"

namespace app
{

namespace i18n
{

// 语言列表（顺序就是下拉框顺序，照 Python 版 LANGUAGES）
struct LanguageEntry
{
    wchar_t const* code;
    wchar_t const* label;
};

inline LanguageEntry const* languages(size_t& count)
{
    static LanguageEntry const kLangs[] = {
        { L"system", L"跟随系统" },
        { L"zh-Hans", L"简体中文" },
        { L"zh-Hant", L"繁體中文" },
        { L"en", L"English" },
        { L"ja", L"日本語" },
    };
    count = sizeof(kLangs) / sizeof(kLangs[0]);
    return kLangs;
}

// 把任意语言代码归一到受支持的那几个。
// 返回 "zh-Hant" / "en" / "ja" / "zh-Hans"（不返回 "system"）。
inline std::wstring normalise(std::wstring const& code)
{
    if (code.empty())
    {
        return L"zh-Hans";
    }
    std::wstring lower;
    lower.reserve(code.size());
    for (wchar_t ch : code)
    {
        lower += static_cast<wchar_t>(towlower(ch));
    }

    // 繁中：zh-tw / zh-hk / zh-mo / zh-hant
    if (lower.rfind(L"zh", 0) == 0)
    {
        if (lower.find(L"hant") != std::wstring::npos
            || lower.find(L"-tw") != std::wstring::npos
            || lower.find(L"-hk") != std::wstring::npos
            || lower.find(L"-mo") != std::wstring::npos)
        {
            return L"zh-Hant";
        }
        return L"zh-Hans";
    }
    if (lower.rfind(L"ja", 0) == 0)
    {
        return L"ja";
    }
    if (lower.rfind(L"en", 0) == 0)
    {
        return L"en";
    }
    return L"zh-Hans";
}

// 系统语言
inline std::wstring system_language()
{
    wchar_t buf[LOCALE_NAME_MAX_LENGTH]{};
    if (::GetUserDefaultLocaleName(buf, LOCALE_NAME_MAX_LENGTH) > 0)
    {
        return normalise(buf);
    }
    return L"zh-Hans";
}

// 解析设置里的 language 字段：system 走系统，其它走归一化
inline std::wstring resolve(std::wstring const& requested)
{
    if (requested.empty() || requested == L"system")
    {
        return system_language();
    }
    return normalise(requested);
}

// 当前生效的语言（启动时从 settings 算一次；改设置后调 set_language）
inline std::wstring& current()
{
    static std::wstring lang = []()
    {
        return system_language();
    }();
    return lang;
}

inline void set_language(std::wstring const& requested)
{
    current() = resolve(requested);
}

inline std::wstring const& language()
{
    return current();
}

// 查表。code 是已归一的语言（zh-Hans/zh-Hant/en/ja）。
inline std::wstring translate(std::wstring const& text, std::wstring const& lang)
{
    if (lang == L"zh-Hans" || text.empty())
    {
        return text;   // 源文就是简中，不用查
    }
    auto const& data = table();
    auto it = data.find(text);
    if (it == data.end())
    {
        return text;   // 未翻译 -> 退化到中文
    }
    int column = 0;    // 0=繁中 1=English 2=日本語
    if (lang == L"en")
    {
        column = 1;
    }
    else if (lang == L"ja")
    {
        column = 2;
    }
    return it->second[column];
}

// 用当前语言翻译
inline std::wstring t(std::wstring const& text)
{
    return translate(text, current());
}

// 便捷重载：字面量直接用
inline std::wstring t(wchar_t const* text)
{
    return translate(std::wstring(text), current());
}

// 设置页的「界面语言」下拉用：返回当前选中项的索引
inline int selected_index(std::wstring const& requested)
{
    size_t n = 0;
    auto const* langs = languages(n);
    for (size_t i = 0; i < n; ++i)
    {
        if (requested == langs[i].code)
        {
            return static_cast<int>(i);
        }
    }
    return 0;   // 缺省「跟随系统」
}

}  // namespace i18n
}  // namespace app
