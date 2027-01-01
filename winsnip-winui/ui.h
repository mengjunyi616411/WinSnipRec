// ui.h —— 把 WinUI 3 控件当代码搭的小工具
//
// 不用 XAML，所以每个控件都要手写属性。这里封装常用的几段：
// 文字、设置行（标题 + 副标题 + 右侧控件）、分组卡片、常用控件。
#pragma once

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Text.h>
#include <winrt/Microsoft.UI.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Shapes.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Microsoft.UI.Input.h>

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <string>
#include <string_view>

#include "appearance.h"
#include "theme.h"

namespace ui
{
namespace ctl = winrt::Microsoft::UI::Xaml::Controls;
namespace xaml = winrt::Microsoft::UI::Xaml;
namespace media = winrt::Microsoft::UI::Xaml::Media;
namespace shapes = winrt::Microsoft::UI::Xaml::Shapes;
// theme.h 里是全局 namespace theme，这里做个别名让 ui::theme:: 也能用
namespace theme = ::theme;

// ---- 基础文字 ----
inline ctl::TextBlock Text(std::wstring_view s, double size = theme::font_body,
                           double weight = 400)
{
    ctl::TextBlock t;
    // 所有通过 UI 工厂创建的文本都走翻译表：表里没有的（路径、动态消息、
    // 已经是译文的字符串）原样返回，所以可以只在这里接一次，覆盖整个界面。
    t.Text(winrt::hstring(app::i18n::t(std::wstring(s))));
    t.FontSize(size);
    t.FontWeight(winrt::Windows::UI::Text::FontWeight{ static_cast<uint16_t>(weight) });
    // Windows 10 风格用经典 Segoe UI（Win11 默认是 Segoe UI Variable）
    if (app::appearance::is_win10())
    {
        t.FontFamily(media::FontFamily{ L"Segoe UI, Microsoft YaHei UI" });
    }
    // TextWrapping 属于 Microsoft::UI::Xaml 命名空间，不是 Controls
    t.TextWrapping(xaml::TextWrapping::Wrap);
    return t;
}

inline media::SolidColorBrush Brush(winrt::Windows::UI::Color c)
{
    return media::SolidColorBrush{ c };
}

// 颜色混合：t=0 为 a，t=1 为 b（保留 a 的 alpha）
inline winrt::Windows::UI::Color MixColor(winrt::Windows::UI::Color a,
                                          winrt::Windows::UI::Color b, double t)
{
    auto mix = [t](unsigned char x, unsigned char y)
    {
        return static_cast<unsigned char>(x + (y - x) * t + 0.5);
    };
    return winrt::Windows::UI::Color{ a.A, mix(a.R, b.R), mix(a.G, b.G), mix(a.B, b.B) };
}

// 给自绘 Border 按钮加悬停 / 按下反馈。
// 注意：三个画刷都在这里预先建好，事件里只做赋值，不新建画刷；
// 处理器也不捕获控件本身，避免「控件 -> 处理器 -> 控件」循环引用。
inline void AttachHoverPress(ctl::Border const& b,
                             winrt::Windows::UI::Color normal,
                             winrt::Windows::UI::Color hover,
                             winrt::Windows::UI::Color pressed)
{
    struct State
    {
        media::SolidColorBrush normal{ nullptr };
        media::SolidColorBrush hover{ nullptr };
        media::SolidColorBrush pressed{ nullptr };
        bool hovering = false;
        bool pressing = false;
    };
    auto st = std::make_shared<State>();
    st->normal = Brush(normal);
    st->hover = Brush(hover);
    st->pressed = Brush(pressed);
    b.Background(st->normal);

    auto apply = [](State& s, ctl::Border const& border)
    {
        border.Background(s.pressing ? s.pressed : (s.hovering ? s.hover : s.normal));
    };
    b.PointerEntered([st, apply](winrt::Windows::Foundation::IInspectable const& sender,
                                 xaml::Input::PointerRoutedEventArgs const&)
    {
        st->hovering = true;
        if (auto border = sender.try_as<ctl::Border>()) { apply(*st, border); }
    });
    b.PointerExited([st, apply](winrt::Windows::Foundation::IInspectable const& sender,
                                xaml::Input::PointerRoutedEventArgs const&)
    {
        st->hovering = false;
        st->pressing = false;
        if (auto border = sender.try_as<ctl::Border>()) { apply(*st, border); }
    });
    b.PointerPressed([st, apply](winrt::Windows::Foundation::IInspectable const& sender,
                                 xaml::Input::PointerRoutedEventArgs const& e)
    {
        st->pressing = true;
        if (auto border = sender.try_as<ctl::Border>())
        {
            border.CapturePointer(e.Pointer());
            apply(*st, border);
        }
    });
    b.PointerReleased([st, apply](winrt::Windows::Foundation::IInspectable const& sender,
                                  xaml::Input::PointerRoutedEventArgs const& e)
    {
        st->pressing = false;
        if (auto border = sender.try_as<ctl::Border>())
        {
            border.ReleasePointerCapture(e.Pointer());
            apply(*st, border);
        }
    });
    b.PointerCaptureLost([st, apply](winrt::Windows::Foundation::IInspectable const& sender,
                                     xaml::Input::PointerRoutedEventArgs const&)
    {
        st->pressing = false;
        if (auto border = sender.try_as<ctl::Border>()) { apply(*st, border); }
    });
    b.PointerCanceled([st, apply](winrt::Windows::Foundation::IInspectable const& sender,
                                  xaml::Input::PointerRoutedEventArgs const&)
    {
        st->hovering = false;
        st->pressing = false;
        if (auto border = sender.try_as<ctl::Border>()) { apply(*st, border); }
    });
}

// 取一个"悬停色"：给的色有效就用它，否则在当前底色上提亮一点
inline media::SolidColorBrush Brightness(winrt::Windows::UI::Color wanted,
                                         media::Brush const& current,
                                         winrt::Windows::UI::Color fallback)
{
    if (wanted.A != 0)
    {
        return Brush(wanted);
    }
    if (auto solid = current.try_as<media::SolidColorBrush>())
    {
        auto c = solid.Color();
        return Brush(winrt::Windows::UI::Color{
            c.A,
            static_cast<unsigned char>((std::min)(255, c.R + 12)),
            static_cast<unsigned char>((std::min)(255, c.G + 12)),
            static_cast<unsigned char>((std::min)(255, c.B + 12)) });
    }
    return Brush(fallback);
}

inline ctl::TextBlock Body(std::wstring_view s) { return Text(s, theme::font_body, 400); }
inline ctl::TextBlock BodyStrong(std::wstring_view s) { return Text(s, theme::font_body, 600); }
inline ctl::TextBlock Caption(std::wstring_view s) { return Text(s, theme::font_caption, 400); }
inline ctl::TextBlock Subtitle(std::wstring_view s) { return Text(s, theme::font_subtitle, 600); }
inline ctl::TextBlock Title(std::wstring_view s) { return Text(s, theme::font_title, 600); }
inline ctl::TextBlock TitleLarge(std::wstring_view s) { return Text(s, theme::font_title_large, 600); }

inline ctl::Border Spacer(double height)
{
    ctl::Border b;
    b.Height(height);
    return b;
}

inline ctl::TextBlock SectionHeader(std::wstring_view s, media::Brush const& fg)
{
    auto t = Text(s, theme::font_body, 600);
    t.Foreground(fg);
    t.Margin({ 0, theme::space_24, 0, theme::space_8 });
    return t;
}

// ---- 一条设置行 ----
struct SettingRow
{
    ctl::Grid root{ nullptr };
    ctl::TextBlock title{ nullptr };
    ctl::TextBlock subtitle{ nullptr };
};

inline SettingRow MakeSettingRow(std::wstring_view title, std::wstring_view subtitle,
                                 xaml::UIElement const& control,
                                 media::Brush const& fg_primary,
                                 media::Brush const& fg_secondary,
                                 media::Brush const& divider)
{
    SettingRow row;

    ctl::Grid grid;
    grid.MinHeight(theme::list_item_height);
    grid.Padding({ 0, theme::space_12, 0, theme::space_12 });

    // GridLength / GridUnitType 也在 Microsoft::UI::Xaml 命名空间
    xaml::GridLength star{ 1, xaml::GridUnitType::Star };
    xaml::GridLength autolength{ 0, xaml::GridUnitType::Auto };

    ctl::ColumnDefinition c0;
    c0.Width(star);
    ctl::ColumnDefinition c1;
    c1.Width(autolength);
    grid.ColumnDefinitions().Append(c0);
    grid.ColumnDefinitions().Append(c1);

    ctl::StackPanel left;
    left.Spacing(theme::space_2);
    left.VerticalAlignment(xaml::VerticalAlignment::Center);

    row.title = Body(title);
    row.title.Foreground(fg_primary);
    left.Children().Append(row.title);

    if (!subtitle.empty())
    {
        row.subtitle = Caption(subtitle);
        row.subtitle.Foreground(fg_secondary);
        left.Children().Append(row.subtitle);
    }

    ctl::Grid::SetColumn(left, 0);
    grid.Children().Append(left);

    ctl::StackPanel right;
    right.VerticalAlignment(xaml::VerticalAlignment::Center);
    right.HorizontalAlignment(xaml::HorizontalAlignment::Right);
    right.Children().Append(control);
    ctl::Grid::SetColumn(right, 1);
    grid.Children().Append(right);

    ctl::Border bottom;
    bottom.Height(1);
    bottom.Background(divider);
    bottom.VerticalAlignment(xaml::VerticalAlignment::Bottom);
    ctl::Grid::SetColumnSpan(bottom, 2);
    grid.Children().Append(bottom);

    row.root = grid;
    return row;
}

inline ctl::Border Card(xaml::UIElement const& content,
                        media::Brush const& bg,
                        media::Brush const& border)
{
    ctl::Border b;
    const double radius = app::appearance::radius_flyout();
    b.CornerRadius({ radius, radius, radius, radius });
    b.Background(bg);
    b.BorderBrush(border);
    b.BorderThickness({ 1, 1, 1, 1 });
    b.Padding({ theme::space_16, theme::space_4, theme::space_16, theme::space_4 });
    b.Margin({ 0, 0, 0, theme::space_8 });
    b.Child(content);
    return b;
}

// ---- 常用控件 ----
inline ctl::ToggleSwitch MakeToggle(bool on,
                                    std::function<void(bool)> on_change = nullptr)
{
    ctl::ToggleSwitch t;
    t.IsOn(on);
    t.OnContent(nullptr);
    t.OffContent(nullptr);
    t.MinWidth(40);
    if (on_change)
    {
        // 注意用 sender 取控件，不要把控件捕获进 lambda —— 那会形成
        // 控件 -> handler -> 控件 的强引用环，控件永远不释放。
        t.Toggled([on_change](winrt::Windows::Foundation::IInspectable const& sender,
                              xaml::RoutedEventArgs const&)
        {
            if (auto sw = sender.try_as<ctl::ToggleSwitch>())
            {
                on_change(sw.IsOn());
            }
        });
    }
    return t;
}

inline ctl::ComboBox MakeCombo(std::initializer_list<std::wstring_view> items,
                                int selected = 0,
                                std::function<void(int)> on_change = nullptr)
{
    ctl::ComboBox c;
    c.Height(theme::control_height);
    c.MinWidth(132);
    for (auto s : items)
    {
        c.Items().Append(winrt::box_value(
            winrt::hstring(app::i18n::t(std::wstring(s)))));
    }
    if (selected >= 0 && selected < static_cast<int>(items.size()))
    {
        c.SelectedIndex(selected);
    }
    if (on_change)
    {
        c.SelectionChanged([on_change](winrt::Windows::Foundation::IInspectable const& sender,
                                       ctl::SelectionChangedEventArgs const&)
        {
            if (auto box = sender.try_as<ctl::ComboBox>())
            {
                on_change(box.SelectedIndex());
            }
        });
    }
    return c;
}

// 自绘按钮：不用 ctl::Button —— 它的默认模板依赖 XamlControlsResources，
// 在 unpackaged 纯代码 C++ 里加载不到，控件建出来后会 0xC0000005 崩掉
// （实测「更新」组里的三个按钮就是这个原因，内存涨 24 MB 后崩）。
// Border + TextBlock + Tapped 完全够用，还能精确控制尺寸与配色。
inline ctl::Border MakeButton(std::wstring_view label, bool accent = false,
                              winrt::Windows::UI::Color accent_color = {},
                              winrt::Windows::UI::Color normal_bg = {},
                              winrt::Windows::UI::Color hover_bg = {},
                              winrt::Windows::UI::Color fg_color = {})
{
    auto ac = app::appearance::colors();
    bool use_accent = accent && accent_color.A != 0;
    winrt::Windows::UI::Color base = use_accent ? accent_color
        : (normal_bg.A != 0 ? normal_bg : winrt::Windows::UI::Colors::Transparent());
    winrt::Windows::UI::Color hover = use_accent
        ? MixColor(accent_color, winrt::Windows::UI::Colors::White(), 0.12)
        : (hover_bg.A != 0 ? hover_bg : ac.control_bg_hover);
    winrt::Windows::UI::Color pressed = use_accent
        ? MixColor(accent_color, winrt::Windows::UI::Colors::Black(), 0.15)
        : (normal_bg.A != 0 ? MixColor(normal_bg, winrt::Windows::UI::Colors::Black(), 0.08)
                            : ac.control_bg_pressed);
    auto txt = Text(label, theme::font_body, 400);
    if (fg_color.A != 0)
    {
        txt.Foreground(Brush(fg_color));
    }
    else if (!use_accent)
    {
        txt.Foreground(Brush(ac.text_primary));
    }
    txt.TextAlignment(xaml::TextAlignment::Center);
    txt.VerticalAlignment(xaml::VerticalAlignment::Center);
    txt.HorizontalAlignment(xaml::HorizontalAlignment::Center);

    auto b = ctl::Border();
    b.Child(txt);
    b.Height(theme::control_height);
    b.MinWidth(88);
    b.Padding({ theme::space_12, 0, theme::space_12, 0 });
    const double radius = app::appearance::radius_control();
    b.CornerRadius({ radius, radius, radius, radius });
    b.BorderThickness({ 1, 1, 1, 1 });
    b.BorderBrush(Brush(ac.control_border));

    if (use_accent)
    {
        b.BorderBrush(Brush(accent_color));
        txt.Foreground(Brush(winrt::Windows::UI::Colors::White()));
    }

    AttachHoverPress(b, base, hover, pressed);
    return b;
}





}  // namespace ui
