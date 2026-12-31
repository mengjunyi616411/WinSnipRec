// appearance.h —— 当前生效的主题（浅色 / 深色 / 跟随系统）
//
// 照 Python 版 winsnip/theme.py 的 ThemeState.dark：
//   mode = dark  -> 深色
//   mode = light -> 浅色
//   mode = system -> 读 HKCU\...\Themes\Personalize\AppsUseLightTheme
#pragma once

#include <windows.h>

#include <string>

#include <winrt/Microsoft.UI.Xaml.h>

#include "config.h"
#include "theme.h"

namespace app
{
namespace appearance
{

// Windows 是否把应用设成了深色（AppsUseLightTheme == 0）
inline bool system_dark()
{
    DWORD light = 1;
    DWORD size = sizeof(light);
    HKEY key = nullptr;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER,
                        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                        0, KEY_READ, &key) == ERROR_SUCCESS)
    {
        ::RegQueryValueExW(key, L"AppsUseLightTheme", nullptr, nullptr,
                           reinterpret_cast<LPBYTE>(&light), &size);
        ::RegCloseKey(key);
    }
    return light == 0;
}

// 当前生效的明暗设置
inline bool is_dark()
{
    auto const& mode = settings().theme;
    if (mode == L"dark") { return true; }
    if (mode == L"light") { return false; }
    return system_dark();
}

inline theme::Colors colors()
{
    return is_dark() ? theme::dark() : theme::light();
}

inline winrt::Microsoft::UI::Xaml::ElementTheme element_theme()
{
    return is_dark() ? winrt::Microsoft::UI::Xaml::ElementTheme::Dark
                     : winrt::Microsoft::UI::Xaml::ElementTheme::Light;
}

}  // namespace appearance
}  // namespace app
