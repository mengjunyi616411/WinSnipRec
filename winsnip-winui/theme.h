// theme.h —— WinUI 3 / Fluent 2 的颜色与尺寸常量
//
// 和 Python 版 winsnip/theme.py 里的规范常量一一对应，
// 保证两个实现看起来是同一套设计。
#pragma once

#include <winrt/Windows.UI.h>

namespace theme
{
// ---- 圆角（WinUI 3 标尺）----
constexpr double radius_control = 4.0;
constexpr double radius_flyout = 8.0;
constexpr double radius_window = 8.0;

// ---- 间距（一律 4 的倍数）----
constexpr double space_2 = 2;
constexpr double space_4 = 4;
constexpr double space_8 = 8;
constexpr double space_12 = 12;
constexpr double space_16 = 16;
constexpr double space_20 = 20;
constexpr double space_24 = 24;
constexpr double space_32 = 32;

// ---- 字号（WinUI 的六档）----
constexpr double font_caption = 12;
constexpr double font_body = 14;
constexpr double font_body_strong = 14;
constexpr double font_subtitle = 20;
constexpr double font_title = 28;
constexpr double font_title_large = 40;
constexpr double font_display = 68;

// ---- 控件尺寸 ----
constexpr double control_height = 32;
constexpr double control_height_large = 40;
constexpr double list_item_height = 56;
constexpr double icon_standard = 20;
constexpr double icon_large = 24;

struct Colors
{
    winrt::Windows::UI::Color window_bg;
    winrt::Windows::UI::Color card_bg;
    winrt::Windows::UI::Color text_primary;
    winrt::Windows::UI::Color text_secondary;
    winrt::Windows::UI::Color separator;
    winrt::Windows::UI::Color accent;
    // 控件 / 飞出菜单的配色（照 winsnip/theme.py 的 LIGHT / DARK 调色板）
    winrt::Windows::UI::Color control_bg;
    winrt::Windows::UI::Color control_bg_hover;
    winrt::Windows::UI::Color control_bg_pressed;
    winrt::Windows::UI::Color control_border;
    winrt::Windows::UI::Color text_disabled;
    winrt::Windows::UI::Color danger;
    winrt::Windows::UI::Color flyout_bg;
    winrt::Windows::UI::Color flyout_border;
    winrt::Windows::UI::Color toggle_track;
    winrt::Windows::UI::Color toggle_selected;
};

inline winrt::Windows::UI::Color rgb(unsigned char r, unsigned char g, unsigned char b,
                                     unsigned char a = 255)
{
    return winrt::Windows::UI::Color{ a, r, g, b };
}

// 和 winsnip/theme.py 的 win11_light 对齐
inline Colors light()
{
    return Colors{
        rgb(0xF3, 0xF3, 0xF3),
        rgb(0xFF, 0xFF, 0xFF),
        rgb(0x1A, 0x1A, 0x1B),
        rgb(0x5D, 0x5D, 0x5D),
        rgb(0xDC, 0xE1, 0xE5),
        rgb(0x00, 0x67, 0xC0),
        rgb(0xFF, 0xFF, 0xFF),
        rgb(0xF5, 0xF5, 0xF5),
        rgb(0xEF, 0xEF, 0xEF),
        rgb(0xE1, 0xE6, 0xEA),
        rgb(0x9A, 0x9A, 0x9A),
        rgb(0xC4, 0x2B, 0x1C),
        rgb(0xF9, 0xF9, 0xF9),
        rgb(0xE1, 0xE6, 0xEA),
        rgb(0xE7, 0xED, 0xF2),
        rgb(0xFF, 0xFF, 0xFF),
    };
}

// 和 winsnip/theme.py 的 win11_dark 对齐（window_bg 是用户指定的 #2C2C2C）
inline Colors dark()
{
    return Colors{
        rgb(0x2C, 0x2C, 0x2C),
        rgb(0x2D, 0x2D, 0x2D),
        rgb(0xFF, 0xFF, 0xFF),
        rgb(0xC8, 0xC8, 0xC8),
        rgb(0x3A, 0x3A, 0x3A),
        rgb(0x60, 0xCD, 0xFF),
        rgb(0x2D, 0x2D, 0x2D),
        rgb(0x33, 0x33, 0x33),
        rgb(0x3A, 0x3A, 0x3A),
        rgb(0x3D, 0x3D, 0x3D),
        rgb(0x78, 0x78, 0x78),
        rgb(0xFF, 0x99, 0xA4),
        rgb(0x2C, 0x2C, 0x2C),
        rgb(0x3D, 0x3D, 0x3D),
        rgb(0x2A, 0x2A, 0x2A),
        rgb(0x3B, 0x3B, 0x3B),
    };
}

}  // namespace theme
