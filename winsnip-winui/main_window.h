// main_window.h —— 主窗口：左侧 NavigationView + 右侧内容区
//
// 对应 Python 版的 winsnip/ui/main_window.py。
// 导航项：截图 / 录屏 / 设置 / 打开保存文件夹。
//
// 用函数而不是自定义类：WinUI 的 Page / Window 都是 WinRT 类型，
// 自定义子类要过 winrt::make + IDL，这里不需要那么重。
#pragma once

#include <shellapi.h>

#include "ui.h"
#include "settings_page.h"

namespace app
{

// 窗口要活到进程结束，放一个文件级静态变量里
inline winrt::Microsoft::UI::Xaml::Window g_window{ nullptr };

namespace detail
{

inline void CreateMainWindowImpl()
{
    winrt::Microsoft::UI::Xaml::Window window;
    window.Title(L"WinSnipRec");

    auto c = ui::theme::dark();
    auto fg1 = ui::Brush(c.text_primary);
    auto fg2 = ui::Brush(c.text_secondary);

    // ---- 左侧导航 ----
    auto nav = ui::ctl::NavigationView();
    nav.PaneDisplayMode(ui::ctl::NavigationViewPaneDisplayMode::Left);
    nav.IsBackButtonVisible(ui::ctl::NavigationViewBackButtonVisible::Collapsed);
    nav.IsSettingsVisible(false);   // 自己加一项，才能中文化
    nav.IsPaneOpen(true);
    nav.OpenPaneLength(220);

    auto makeItem = [](std::wstring_view label, std::wstring_view glyph)
    {
        auto mi = ui::ctl::NavigationViewItem();
        mi.Content(winrt::box_value(winrt::hstring(label)));

        auto icon = ui::ctl::FontIcon();
        icon.Glyph(winrt::hstring(glyph));
        icon.FontFamily(ui::media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
        icon.FontSize(ui::theme::icon_standard);
        mi.Icon(icon);
        return mi;
    };

    nav.MenuItems().Append(makeItem(L"截图", L"\uE722"));           // Camera
    nav.MenuItems().Append(makeItem(L"录屏", L"\uE714"));           // Record
    nav.MenuItems().Append(makeItem(L"设置", L"\uE713"));           // Settings
    nav.MenuItems().Append(makeItem(L"打开保存文件夹", L"\uE838"));  // FolderOpen

    // ---- 占位页 ----
    auto makePlaceholder = [&](std::wstring_view title, std::wstring_view desc)
    {
        auto sp = ui::ctl::StackPanel();
        sp.Padding({ ui::theme::space_32, ui::theme::space_32,
                     ui::theme::space_32, ui::theme::space_32 });
        sp.Spacing(ui::theme::space_12);

        auto h = ui::Title(title);
        h.Foreground(fg1);
        sp.Children().Append(h);

        auto d = ui::Body(desc);
        d.Foreground(fg2);
        sp.Children().Append(d);

        auto note = ui::Caption(L"（这一页还没实现，先验证导航与布局是否正常）");
        note.Foreground(fg2);
        note.Margin({ 0, ui::theme::space_16, 0, 0 });
        sp.Children().Append(note);
        return sp;
    };

    auto capturePanel = makePlaceholder(
        L"截图", L"框选屏幕区域、窗口或全屏，保存为 PNG 或复制到剪贴板。");
    auto recordPanel = makePlaceholder(
        L"录屏", L"框选区域、窗口或全屏录制，输出 H.264 MP4。");
    auto settingsPanel = makePlaceholder(
        L"设置", L"（先放占位，单独验证 SettingsPage 是否稳定）");

    auto host = ui::ctl::Grid();
    host.Children().Append(capturePanel);
    nav.Content(host);

    // 注意：lambda 捕获 nav / host / 页面，生命周期跟随 nav，
    // 只要窗口还活着就没问题。
    nav.SelectionChanged([nav, host, capturePanel, recordPanel, settingsPanel]
                         (auto const&, auto const&)
    {
        auto idx = nav.SelectedItem().try_as<ui::ctl::NavigationViewItem>();
        if (!idx)
        {
            return;
        }
        auto label = winrt::unbox_value<winrt::hstring>(idx.Content());

        host.Children().Clear();
        if (label == L"设置")
        {
            // 每次新建，避免同一个 UIElement 被两个父容器抢
            host.Children().Append(settingsPanel);
        }
        else if (label == L"录屏")
        {
            host.Children().Append(recordPanel);
        }
        else if (label == L"打开保存文件夹")
        {
            host.Children().Append(capturePanel);
            nav.SelectedItem(nav.MenuItems().GetAt(0));
            ::ShellExecuteW(nullptr, L"open",
                            L"C:\\Users\\Administrator\\Videos\\录制",
                            nullptr, nullptr, SW_SHOWNORMAL);
        }
        else
        {
            host.Children().Append(capturePanel);
        }
    });

    nav.SelectedItem(nav.MenuItems().GetAt(0));
    window.Content(nav);

    if (auto aw = window.AppWindow())
    {
        aw.Resize({ 1100, 780 });
        aw.Title(L"WinSnipRec — WinUI 3 骨架");
    }

    window.Activate();
    g_window = window;
}

}  // namespace detail

inline void CreateMainWindow()
{
    detail::CreateMainWindowImpl();
}

// 让调用方把窗口存进自己的成员里，避免全局静态变量的生命周期问题
inline winrt::Microsoft::UI::Xaml::Window& LastWindow()
{
    return g_window;
}

}  // namespace app
