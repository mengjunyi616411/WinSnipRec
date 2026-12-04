// nav.h —— 自建左侧导航
//
// 不用 NavigationView：它的模板依赖一整套 XamlControlsResources 主题资源，
// 而纯代码式 C++ 没有干净的加载时机（构造函数里 Resources() 抛 E_UNEXPECTED，
// OnLaunched 里又太晚）。改用 Grid + Border + TextBlock + Rectangle 手搭，
// 这些基础控件不依赖那套资源，行为完全可控。
//
// 视觉照 WinUI 3 的 NavigationView：
//   项高 40，圆角 4，选中时左侧 3px 指示条 + 半透明底
//
// ⚠ 悬停高亮为什么没有：
//   一开始用 PointerEntered/PointerExited 里改 Background 来做，结果那是死循环 ——
//   改 Background 让元素的命中测试失效 → 触发 PointerExited（恢复背景）→
//   背景恢复后又能命中 → 触发 PointerEntered → …… 每轮都新建 SolidColorBrush，
//   内存 20 秒内从 63 MB 涨到 289 MB，随后 0xC0000005 崩在 shell.exe 内部。
//   要做悬停效果得用 VisualStateManager，或者 PointerMoved + 时间节流，
//   不能在指针事件里同步改 Background。
#pragma once

#include <string>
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
                           ui::media::Brush const& accent)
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
    // 必须给非 null 背景，否则 Border 不参与命中测试，Tapped 收不到
    border.Background(ui::Brush(winrt::Windows::UI::Colors::Transparent()));
    border.Child(grid);
    item.root = border;

    return item;
}

// 设置选中态。注意：只在点击时调一次，不要在指针事件里反复调。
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
