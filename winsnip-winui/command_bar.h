// command_bar.h —— 顶部命令栏
//
// 照 Python 版 main_window.py 的 _build() L266-297：
//   固定高度 56，内边距 (16, 0, 16, 0)，间距 10
//   [新建]  [截图|录屏]  [形状▾]  [音频▾]  ← 弹性空白 →  [⋯]
//
// 按钮尺寸也照抄：
//   新建      FluentButton，高 36，字号 14，accent 图标
//   形状/音频  IconButton 64×36，带 chevron
//   更多      IconButton 40×36
#pragma once

#include <functional>
#include <string>

#include "segmented.h"
#include "vector_icons.h"
#include "ui.h"

namespace app
{

namespace detail
{

// 带 chevron 的图标按钮。
// icon_element 可以是 FontIcon，也可以是 vector_icons 里画出来的 Path。
inline ui::ctl::Border MakeIconButton(ui::xaml::UIElement icon_element,
                                      double width,
                                      double height,
                                      bool with_chevron,
                                      winrt::Windows::UI::Color fg,
                                      winrt::Windows::UI::Color hover_bg,
                                      std::function<void()> on_click)
{
    auto row = ui::ctl::StackPanel();
    row.Orientation(ui::ctl::Orientation::Horizontal);
    row.Spacing(4);
    row.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
    row.VerticalAlignment(ui::xaml::VerticalAlignment::Center);

    row.Children().Append(icon_element);

    if (with_chevron)
    {
        auto chev = ui::ctl::FontIcon();
        chev.Glyph(L"\uE70D");   // ChevronDown
        chev.FontFamily(ui::media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
        chev.FontSize(9);
        chev.Foreground(ui::Brush(fg));
        chev.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
        row.Children().Append(chev);
    }

    auto b = ui::ctl::Border();
    b.Child(row);
    b.Width(width);
    b.Height(height);
    const double corner = app::appearance::radius_control();
    b.CornerRadius({ corner, corner, corner, corner });
    ui::AttachHoverPress(b, winrt::Windows::UI::Colors::Transparent(), hover_bg,
                         ui::MixColor(hover_bg, winrt::Windows::UI::Colors::Black(), 0.12));
    b.Tapped([on_click](winrt::Windows::Foundation::IInspectable const&,
                        ui::xaml::Input::TappedRoutedEventArgs const&)
    {
        if (on_click) { on_click(); }
    });
    return b;
}

// 「新建」按钮：accent 图标 + 文字
inline ui::ctl::Border MakeNewButton(std::wstring_view label,
                                     winrt::Windows::UI::Color fg,
                                     winrt::Windows::UI::Color accent,
                                     winrt::Windows::UI::Color hover_bg,
                                     std::function<void()> on_click)
{
    auto row = ui::ctl::StackPanel();
    row.Orientation(ui::ctl::Orientation::Horizontal);
    row.Spacing(8);
    row.Padding({ 12, 0, 16, 0 });
    row.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
    row.VerticalAlignment(ui::xaml::VerticalAlignment::Center);

    auto icon = ui::ctl::FontIcon();
    icon.Glyph(L"\uE710");   // Add
    icon.FontFamily(ui::media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
    icon.FontSize(16);
    icon.Foreground(ui::Brush(accent));
    icon.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
    row.Children().Append(icon);

    auto tx = ui::Text(label, 14, 400);
    tx.Foreground(ui::Brush(fg));
    tx.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
    row.Children().Append(tx);

    auto b = ui::ctl::Border();
    b.Child(row);
    b.Height(36);
    const double corner = app::appearance::radius_control();
    b.CornerRadius({ corner, corner, corner, corner });
    ui::AttachHoverPress(b, winrt::Windows::UI::Colors::Transparent(), hover_bg,
                         ui::MixColor(hover_bg, winrt::Windows::UI::Colors::Black(), 0.12));
    b.Tapped([on_click](winrt::Windows::Foundation::IInspectable const&,
                        ui::xaml::Input::TappedRoutedEventArgs const&)
    {
        if (on_click) { on_click(); }
    });
    return b;
}

}  // namespace detail

// 命令栏的产物：整条栏 + 需要用到的子控件（外面要改状态时用）
struct CommandBar
{
    ui::ctl::Grid root{ nullptr };
    Segmented segmented;
    ui::ctl::Border shape_button{ nullptr };
    ui::ctl::Border audio_button{ nullptr };
    ui::ctl::Border more_button{ nullptr };   // 「⋯」，菜单要从它旁边弹出
};

inline CommandBar MakeCommandBar(int mode,          // 0 = 截图, 1 = 录屏
                                 ui::xaml::UIElement shape_icon,
                                 ui::xaml::UIElement audio_icon,
                                 winrt::Windows::UI::Color fg,
                                 winrt::Windows::UI::Color fg_secondary,
                                 winrt::Windows::UI::Color accent,
                                 winrt::Windows::UI::Color hover_bg,
                                 std::function<void()> on_new,
                                 std::function<void(int)> on_mode,
                                 std::function<void()> on_shape,
                                 std::function<void()> on_audio,
                                 std::function<void()> on_more)
{
    CommandBar cb;

    auto bar = ui::ctl::Grid();
    bar.Height(56);

    // 一条水平排列的 StackPanel 就够，右边的「更多」靠外层 Grid 右侧对齐
    auto row = ui::ctl::StackPanel();
    row.Orientation(ui::ctl::Orientation::Horizontal);
    row.Spacing(10);
    row.Padding({ 16, 0, 16, 0 });
    row.VerticalAlignment(ui::xaml::VerticalAlignment::Center);

    row.Children().Append(detail::MakeNewButton(L"新建", fg, accent, hover_bg, on_new));

    auto ac = app::appearance::colors();
    cb.segmented = Segmented::Make({ L"截图", L"录屏" }, mode, 48, 36,
                                   accent, fg_secondary,
                                   ac.toggle_track, ac.toggle_selected, on_mode);
    row.Children().Append(cb.segmented.root());

    cb.shape_button = detail::MakeIconButton(shape_icon, 64, 36, true,
                                             fg, hover_bg, on_shape);
    row.Children().Append(cb.shape_button);

    cb.audio_button = detail::MakeIconButton(audio_icon, 64, 36, true,
                                             fg, hover_bg, on_audio);
    row.Children().Append(cb.audio_button);

    ui::ctl::Grid::SetColumn(row, 0);
    bar.Children().Append(row);

    // 右侧的「⋯」，靠 Grid 的第二列贴右
    ui::ctl::ColumnDefinition c0;
    c0.Width(ui::xaml::GridLength{ 1, ui::xaml::GridUnitType::Star });
    ui::ctl::ColumnDefinition c1;
    c1.Width(ui::xaml::GridLength{ 0, ui::xaml::GridUnitType::Auto });
    bar.ColumnDefinitions().Append(c0);
    bar.ColumnDefinitions().Append(c1);

    auto more_icon = ui::ctl::FontIcon();
    more_icon.Glyph(L"\uE712");   // More
    more_icon.FontFamily(ui::media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
    more_icon.FontSize(16);
    more_icon.Foreground(ui::Brush(fg));
    more_icon.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
    auto more = detail::MakeIconButton(more_icon, 40, 36, false, fg, hover_bg, on_more);
    more.Margin({ 0, 0, 8, 0 });
    more.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
    ui::ctl::Grid::SetColumn(more, 1);
    bar.Children().Append(more);

    cb.more_button = more;
    cb.root = bar;
    return cb;
}

}  // namespace app
