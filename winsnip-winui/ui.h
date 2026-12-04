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

#include <initializer_list>
#include <string>
#include <string_view>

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
    t.Text(winrt::hstring(s));
    t.FontSize(size);
    t.FontWeight(winrt::Windows::UI::Text::FontWeight{ static_cast<uint16_t>(weight) });
    // TextWrapping 属于 Microsoft::UI::Xaml 命名空间，不是 Controls
    t.TextWrapping(xaml::TextWrapping::Wrap);
    return t;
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
    b.CornerRadius({ theme::radius_flyout, theme::radius_flyout,
                     theme::radius_flyout, theme::radius_flyout });
    b.Background(bg);
    b.BorderBrush(border);
    b.BorderThickness({ 1, 1, 1, 1 });
    b.Padding({ theme::space_16, theme::space_4, theme::space_16, theme::space_4 });
    b.Margin({ 0, 0, 0, theme::space_8 });
    b.Child(content);
    return b;
}

// ---- 常用控件 ----
inline ctl::ToggleSwitch MakeToggle(bool on)
{
    ctl::ToggleSwitch t;
    t.IsOn(on);
    t.OnContent(nullptr);
    t.OffContent(nullptr);
    t.MinWidth(40);
    return t;
}

inline ctl::ComboBox MakeCombo(std::initializer_list<std::wstring_view> items, int selected = 0)
{
    ctl::ComboBox c;
    c.Height(theme::control_height);
    c.MinWidth(132);
    for (auto s : items)
    {
        c.Items().Append(winrt::box_value(winrt::hstring(s)));
    }
    c.SelectedIndex(selected);
    return c;
}

inline ctl::Button MakeButton(std::wstring_view label, bool accent = false)
{
    ctl::Button b;
    b.Content(winrt::box_value(winrt::hstring(label)));
    b.Height(theme::control_height);
    b.MinWidth(88);
    if (accent)
    {
        auto res = xaml::Application::Current().Resources();
        if (res.HasKey(winrt::box_value(L"AccentButtonStyle")))
        {
            b.Style(res.Lookup(winrt::box_value(L"AccentButtonStyle")).as<xaml::Style>());
        }
    }
    return b;
}

inline media::SolidColorBrush Brush(winrt::Windows::UI::Color c)
{
    return media::SolidColorBrush{ c };
}

}  // namespace ui
