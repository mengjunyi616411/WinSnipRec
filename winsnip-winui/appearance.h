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

// 系统本身是不是 Windows 11（build >= 22000）。读注册表而不是 GetVersionEx，
// 后者会被 exe 清单里的兼容性设置骗到。
inline bool system_is_win11()
{
    HKEY key = nullptr;
    if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                        0, KEY_READ, &key) != ERROR_SUCCESS)
    {
        return true;
    }
    wchar_t build[32]{};
    DWORD size = sizeof(build);
    DWORD type = 0;
    LONG ok = ::RegQueryValueExW(key, L"CurrentBuildNumber", nullptr, &type,
                                 reinterpret_cast<LPBYTE>(build), &size);
    ::RegCloseKey(key);
    if (ok == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ))
    {
        return _wtoi(build) >= 22000;
    }
    return true;
}

// 当前生效的界面风格：win11 / win10（system 按系统版本解析）
inline bool is_win10()
{
    auto const& style = settings().style;
    if (style == L"win10") { return true; }
    if (style == L"win11") { return false; }
    return !system_is_win11();
}

inline bool is_win11() { return !is_win10(); }

// 风格相关的圆角（照 Python 版 STYLE_TOKENS）
//   win11: 窗口 8 / 控件 4 / 弹出层 8
//   win10: 窗口 0 / 控件 2 / 弹出层 4
inline double radius_window() { return is_win10() ? 0.0 : theme::radius_window; }
inline double radius_control() { return is_win10() ? 2.0 : theme::radius_control; }
inline double radius_flyout() { return is_win10() ? 4.0 : theme::radius_flyout; }

// 标题栏关闭按钮的悬停红：Win11 偏暗红，Win10 是经典的 #E81123
inline winrt::Windows::UI::Color caption_close_hover()
{
    return is_win10() ? theme::rgb(0xE8, 0x11, 0x23) : theme::rgb(0xC4, 0x2B, 0x1C);
}

// ---- GDI 浮层（控制条 / Toast / 倒计时）用的配色 ----
// 深色保持原来的观感；浅色用调色板里的浅底 + 深字，保证可读。
struct OverlayColors
{
    COLORREF bar_bg;
    COLORREF toast_bg;
    COLORREF countdown_bg;
    COLORREF text;
    COLORREF text_secondary;
    COLORREF text_disabled;
    COLORREF separator;
    COLORREF accent;
    COLORREF accent_fg;
    COLORREF danger;
    COLORREF danger_fg;
    COLORREF dot;
    COLORREF dot_dim;
};

inline OverlayColors overlay_colors()
{
    if (is_dark())
    {
        return OverlayColors{
            RGB(32, 32, 32), RGB(45, 45, 45), RGB(32, 32, 32),
            RGB(255, 255, 255), RGB(180, 180, 180), RGB(150, 150, 150),
            RGB(70, 70, 70), RGB(0, 95, 184), RGB(255, 255, 255),
            RGB(196, 43, 28), RGB(255, 255, 255),
            RGB(232, 17, 35), RGB(140, 12, 24) };
    }
    return OverlayColors{
        RGB(0xF3, 0xF3, 0xF3), RGB(0xF9, 0xF9, 0xF9), RGB(0xF3, 0xF3, 0xF3),
        RGB(0x1A, 0x1A, 0x1B), RGB(0x5D, 0x5D, 0x5D), RGB(0x9A, 0x9A, 0x9A),
        RGB(0xDC, 0xE1, 0xE5), RGB(0x00, 0x67, 0xC0), RGB(0xFF, 0xFF, 0xFF),
        RGB(0xC4, 0x2B, 0x1C), RGB(0xFF, 0xFF, 0xFF),
        RGB(0xE8, 0x11, 0x23), RGB(0xEF, 0xA4, 0xAA) };
}

}  // namespace appearance
}  // namespace app
