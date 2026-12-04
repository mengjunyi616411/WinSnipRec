// nav.h —— 自建左侧导航
//
// 不用 NavigationView：它的模板依赖一整套 XamlControlsResources 主题资源，
// 而纯代码式 C++ 没有干净的加载时机（构造函数里 Resources() 抛 E_UNEXPECTED，
// OnLaunched 里又太晚）。改用 Grid + Border + TextBlock + Rectangle 手搭，
// 这些基础控件不依赖那套资源，行为完全可控。
//
// 视觉照 WinUI 3 的 NavigationView：
//   项高 40，圆角 4，选中时左侧 3px 指示条 + 半透明底
#pragma once

#include <functional>
#include <vector>

#include "ui.h"

namespace app
{

struct NavItem
{
    ui::ctl::Border root{ nullptr };
    ui::shapes::Rectangle indicator{ nullptr };
    ui::ctl::TextBlock label{ nullptr };
    ui::ctl::FontIcon icon{ nullptr };
    std::wstring key;
};

// 一个可点、可高亮的导航项
inline NavItem MakeNavItem(std::wstring_view key, std::wstring_view label,
                           std::wstring_view glyph,
                           ui::media::Brush const& fg_normal,
                           ui::media::Brush const& fg_selected,
                           ui::media::Brush const& accent,
                           ui::media::Brush const& hover_bg)
{
    NavItem item;
    item.key = std::wstring(key);

    auto grid = ui::ctl::Grid();
    grid.Height(40);
    grid.Padding({ ui::theme::space_12, 0, ui::theme::space_12, 0 });

    ui::xaml::GridLength autoL{ 0, ui::xaml::GridUnitType::Auto };
    ui::xaml::GridLength starL{ 1, ui::xaml::GridUnitType::Star };

    ui::ctl::ColumnDefinition c0; c0.Width(autoL);   // 指示条
    ui::ctl::ColumnDefinition c1; c1.Width(autoL);   // 图标
    ui::ctl::ColumnDefinition c2; c2.Width(starL);   // 文字
    grid.ColumnDefinitions().Append(c0);
    grid.ColumnDefinitions().Append(c1);
    grid.ColumnDefinitions().Append(c2);

    // 左侧指示条：默认透明，选中时显示
    auto bar = ui::shapes::Rectangle();
    bar.Width(3);
    bar.Height(16);
    bar.RadiusX(1.5);
    bar.RadiusY(1.5);
    bar.Fill(accent);
    bar.Opacity(0.0);
    bar.HorizontalAlignment(ui::xaml::HorizontalAlignment::Left);
    bar.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
    ui::ctl::Grid::SetColumn(bar, 0);
    grid.Children().Append(bar);
    item.indicator = bar;

    auto ic = ui::ctl::FontIcon();
    ic.Glyph(winrt::hstring(glyph));
    ic.FontFamily(ui::media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
    ic.FontSize(ui::theme::icon_standard);
    ic.Foreground(fg_normal);
    ic.Margin({ ui::theme::space_8, 0, ui::theme::space_12, 0 });
    ic.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
    ui::ctl::Grid::SetColumn(ic, 1);
    grid.Children().Append(ic);
    item.icon = ic;

    auto tx = ui::Body(label);
    tx.Foreground(fg_normal);
    tx.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
    ui::ctl::Grid::SetColumn(tx, 2);
    grid.Children().Append(tx);
    item.label = tx;

    auto border = ui::ctl::Border();
    border.CornerRadius({ ui::theme::radius_control, ui::theme::radius_control,
                          ui::theme::radius_control, ui::theme::radius_control });
    border.Margin({ ui::theme::space_4, 1, ui::theme::space_4, 1 });
    border.Background(winrt::Microsoft::UI::Xaml::Media::SolidColorBrush{
        winrt::Windows::UI::Colors::Transparent() });
    border.Child(grid);
    item.root = border;

    // 悬停高亮
    auto normal_bg = ui::Brush(winrt::Windows::UI::Colors::Transparent());
    border.PointerEntered([border, hover_bg, indicator_state = item.indicator]
                          (auto const&, auto const&)
    {
        if (indicator_state.Opacity() < 0.5)
        {
            border.Background(hover_bg);
        }
    });
    border.PointerExited([border, normal_bg, indicator_state = item.indicator]
                         (auto const&, auto const&)
    {
        if (indicator_state.Opacity() < 0.5)
        {
            border.Background(normal_bg);
        }
    });

    return item;
}

// 设置选中态
inline void SetNavSelected(NavItem& item, bool selected,
                           ui::media::Brush const& fg_normal,
                           ui::media::Brush const& fg_selected,
                           ui::media::Brush const& selected_bg)
{
    item.indicator.Opacity(selected ? 1.0 : 0.0);
    item.label.Foreground(selected ? fg_selected : fg_normal);
    item.icon.Foreground(selected ? fg_selected : fg_normal);
    item.root.Background(selected ? selected_bg
                                  : ui::Brush(winrt::Windows::UI::Colors::Transparent()));
}

}  // namespace app
