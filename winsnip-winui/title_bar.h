// title_bar.h —— 自绘标题栏
//
// 照 Python 版 winsnip/ui/widgets.py 的 TitleBar 抄：
//   高度 44，左内边距 16，间距 8
//   应用图标 16×16 + 标题（字号 12，用 text_secondary）
//   右侧三个 caption 按钮（最小化 / 最大化 / 关闭），尺寸 46×32
//
// WinUI 3 的接法：
//   AppWindow.TitleBar().ExtendsContentIntoTitleBar(true)
//   AppWindow.TitleBar().SetTitleBar(<拖动区元素>)
// 这样系统标题栏隐藏、内容延伸上去，拖动由系统托管，我们只画按钮。
#pragma once

#include <windows.h>

#include <string>

#include "ui.h"

namespace app
{

namespace detail
{

// caption 按钮：46×32，悬停底色，关闭按钮悬停变红
class CaptionButton
{
public:
    enum class Kind { Minimize, Maximize, Close };

    static ui::ctl::Border Make(Kind kind,
                                winrt::Windows::UI::Color fg,
                                winrt::Windows::UI::Color hover_bg,
                                winrt::Windows::UI::Color close_hover_bg,
                                std::function<void()> on_click)
    {
        auto glyph = ui::ctl::FontIcon();
        glyph.FontFamily(ui::media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
        glyph.FontSize(10);
        glyph.Foreground(ui::Brush(fg));
        glyph.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
        glyph.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
        switch (kind)
        {
        case Kind::Minimize: glyph.Glyph(L"\uE921"); break;   // ChromeMinimize
        case Kind::Maximize: glyph.Glyph(L"\uE922"); break;   // ChromeMaximize
        case Kind::Close:    glyph.Glyph(L"\uE8BB"); break;   // ChromeClose
        }

        auto b = ui::ctl::Border();
        b.Child(glyph);
        b.Width(46);
        b.Height(32);
        // caption 按钮贴到窗口边缘，所以圆角只在内容区那一侧
        b.CornerRadius({ 0, 0, 0, 0 });
        b.Background(ui::Brush(winrt::Windows::UI::Colors::Transparent()));

        auto is_close = (kind == Kind::Close);
        auto normal = winrt::Windows::UI::Colors::Transparent();
        auto hover = is_close ? close_hover_bg : hover_bg;
        // 悬停时图标在关闭按钮上要变白
        auto fg_normal = fg;
        auto fg_hover = is_close ? winrt::Windows::UI::Colors::White() : fg;

        b.Tapped([on_click](winrt::Windows::Foundation::IInspectable const&,
                            ui::xaml::Input::TappedRoutedEventArgs const&)
        {
            if (on_click) { on_click(); }
        });
        return b;
    }
};

}  // namespace detail

// 标题栏 + 返回"拖动区"元素（给 SetTitleBar 用）
struct TitleBarResult
{
    ui::ctl::Grid root{ nullptr };          // 整条标题栏
    ui::xaml::UIElement drag_area{ nullptr }; // 交给 SetTitleBar 的元素
};

inline TitleBarResult MakeTitleBar(std::wstring_view title,
                                   std::wstring_view glyph,
                                   winrt::Windows::UI::Color fg,
                                   winrt::Windows::UI::Color hover_bg,
                                   winrt::Windows::UI::Color close_hover_bg,
                                   std::function<void()> on_min,
                                   std::function<void()> on_max,
                                   std::function<void()> on_close,
                                   bool show_buttons = true)
{
    TitleBarResult out;

    auto bar = ui::ctl::Grid();
    bar.Height(44);
    bar.Background(ui::Brush(winrt::Windows::UI::Colors::Transparent()));

    // 两列：左边内容（拖动区），右边按钮
    ui::ctl::ColumnDefinition c0;
    c0.Width(ui::xaml::GridLength{ 1, ui::xaml::GridUnitType::Star });
    ui::ctl::ColumnDefinition c1;
    c1.Width(ui::xaml::GridLength{ 0, ui::xaml::GridUnitType::Auto });
    bar.ColumnDefinitions().Append(c0);
    bar.ColumnDefinitions().Append(c1);

    // ---- 拖动区：图标 + 标题 ----
    auto left = ui::ctl::StackPanel();
    left.Orientation(ui::ctl::Orientation::Horizontal);
    left.Spacing(8);
    left.Padding({ 16, 0, 0, 0 });
    left.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
    // 拖动区要有背景才吃鼠标事件
    left.Background(ui::Brush(winrt::Windows::UI::Colors::Transparent()));

    auto icon = ui::ctl::FontIcon();
    icon.Glyph(winrt::hstring(glyph));
    icon.FontFamily(ui::media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
    icon.FontSize(16);
    icon.Foreground(ui::Brush(fg));
    icon.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
    left.Children().Append(icon);

    auto label = ui::Text(title, 12, 400);
    label.Foreground(ui::Brush(fg));
    label.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
    left.Children().Append(label);

    ui::ctl::Grid::SetColumn(left, 0);
    bar.Children().Append(left);
    out.drag_area = left;

    // ---- 右侧按钮 ----
    auto right = ui::ctl::StackPanel();
    right.Orientation(ui::ctl::Orientation::Horizontal);
    right.Spacing(0);
    right.VerticalAlignment(ui::xaml::VerticalAlignment::Top);
    right.HorizontalAlignment(ui::xaml::HorizontalAlignment::Right);

    // show_buttons=false 时不画自绘按钮 —— 给「用系统 caption 按钮 + 调色」的窗口用。
    // WinUI 3 里 ExtendsContentIntoTitleBar(true) 只让内容延伸，系统按钮仍然在，
    // 再画一套自绘的会和它们重叠（实测：右上角白底系统按钮盖住自绘按钮）。
    if (show_buttons)
    {
        right.Children().Append(detail::CaptionButton::Make(
            detail::CaptionButton::Kind::Minimize, fg, hover_bg, close_hover_bg, on_min));
        right.Children().Append(detail::CaptionButton::Make(
            detail::CaptionButton::Kind::Maximize, fg, hover_bg, close_hover_bg, on_max));
        right.Children().Append(detail::CaptionButton::Make(
            detail::CaptionButton::Kind::Close, fg, hover_bg, close_hover_bg, on_close));
        right.Width(46 * 3.0);
    }

    ui::ctl::Grid::SetColumn(right, 1);
    bar.Children().Append(right);

    // Windows 10 风格：标题栏底下有一条细分隔线（Win11 是融为一体的）
    if (appearance::is_win10())
    {
        auto line = ui::ctl::Border();
        line.Height(1);
        line.Background(ui::Brush(appearance::is_dark()
            ? winrt::Windows::UI::Color{ 20, 255, 255, 255 }
            : winrt::Windows::UI::Color{ 26, 0, 0, 0 }));
        line.VerticalAlignment(ui::xaml::VerticalAlignment::Bottom);
        line.HorizontalAlignment(ui::xaml::HorizontalAlignment::Stretch);
        line.IsHitTestVisible(false);
        ui::ctl::Grid::SetColumnSpan(line, 2);
        bar.Children().Append(line);
    }

    out.root = bar;
    return out;
}

}  // namespace app
