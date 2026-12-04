// main_window.h —— 主窗口：自建左侧导航 + 右侧内容区
//
// 对应 Python 版的 winsnip/ui/main_window.py。
// 导航项：截图 / 录屏 / 设置 / 打开保存文件夹。
//
// 不用 NavigationView —— 见 nav.h 顶部说明。整块布局：
//
//   ┌──────────┬────────────────────────────┐
//   │ 标题      │                            │
//   │ ─────    │                            │
//   │ • 截图   │        内容区               │
//   │   录屏    │                            │
//   │   设置    │                            │
//   │          │                            │
//   │ 版本号    │                            │
//   └──────────┴────────────────────────────┘
#pragma once

#include <shellapi.h>

#include <cstdio>

#include <chrono>
#include <memory>
#include <vector>

#include "nav.h"
#include "ui.h"
#include "actions.h"
#include "capture_page.h"
#include "hotkeys.h"
#include "record_page.h"
#include "settings_page.h"
#include "ui_state.h"
#include "tray.h"

namespace app
{

inline winrt::Microsoft::UI::Xaml::Window g_window{ nullptr };

namespace detail
{

inline void CreateMainWindowImpl()
{
    auto c = ui::theme::dark();
    auto fg1 = ui::Brush(c.text_primary);
    auto fg2 = ui::Brush(c.text_secondary);
    auto accent = ui::Brush(c.accent);
    auto windowBg = ui::Brush(c.window_bg);
    auto cardBg = ui::Brush(c.card_bg);
    auto navBg = ui::Brush(ui::theme::rgb(0x27, 0x27, 0x27));         // 左栏比内容区略深
    auto hoverBg = ui::Brush(ui::theme::rgb(0x33, 0x33, 0x33));
    auto selBg = ui::Brush(ui::theme::rgb(0x3A, 0x3A, 0x3A));

    // ============ 整体：左栏 + 右内容 ============
    auto shell = ui::ctl::Grid();
    shell.Background(windowBg);

    ui::xaml::GridLength autoL{ 0, ui::xaml::GridUnitType::Auto };
    ui::xaml::GridLength starL{ 1, ui::xaml::GridUnitType::Star };
    ui::ctl::ColumnDefinition colNav; colNav.Width(ui::xaml::GridLength{ 220, ui::xaml::GridUnitType::Pixel });
    ui::ctl::ColumnDefinition colBody; colBody.Width(starL);
    shell.ColumnDefinitions().Append(colNav);
    shell.ColumnDefinitions().Append(colBody);

    // ============ 左栏 ============
    auto navPanel = ui::ctl::Grid();
    navPanel.Background(navBg);

    ui::xaml::GridLength autoR{ 0, ui::xaml::GridUnitType::Auto };
    ui::ctl::RowDefinition r0; r0.Height(autoR);   // 标题
    ui::ctl::RowDefinition r1; r1.Height(autoR);   // 分隔
    ui::ctl::RowDefinition r2; r2.Height(starL);   // 导航项
    ui::ctl::RowDefinition r3; r3.Height(autoR);   // 版本号
    navPanel.RowDefinitions().Append(r0);
    navPanel.RowDefinitions().Append(r1);
    navPanel.RowDefinitions().Append(r2);
    navPanel.RowDefinitions().Append(r3);

    // 标题
    auto titleBox = ui::ctl::TextBlock();
    titleBox.Text(L"WinSnipRec");
    titleBox.FontSize(ui::theme::font_subtitle);
    titleBox.FontWeight(winrt::Windows::UI::Text::FontWeight{ 600 });
    titleBox.Foreground(fg1);
    titleBox.Margin({ ui::theme::space_16, ui::theme::space_20,
                      ui::theme::space_16, ui::theme::space_12 });
    ui::ctl::Grid::SetRow(titleBox, 0);
    navPanel.Children().Append(titleBox);

    // 分隔线
    auto sep = ui::shapes::Rectangle();
    sep.Height(1);
    sep.Fill(ui::Brush(c.separator));
    sep.Margin({ ui::theme::space_12, 0, ui::theme::space_12, ui::theme::space_8 });
    ui::ctl::Grid::SetRow(sep, 1);
    navPanel.Children().Append(sep);

    // 导航项
    auto itemsBox = ui::ctl::StackPanel();
    itemsBox.Padding({ 0, ui::theme::space_4, 0, 0 });
    ui::ctl::Grid::SetRow(itemsBox, 2);
    navPanel.Children().Append(itemsBox);

    // 版本号
    auto ver = ui::Caption(L"1.5.0-beta.2 · WinUI 3 骨架");
    ver.Foreground(fg2);
    ver.Margin({ ui::theme::space_16, ui::theme::space_8,
                 ui::theme::space_16, ui::theme::space_16 });
    ui::ctl::Grid::SetRow(ver, 3);
    navPanel.Children().Append(ver);

    ui::ctl::Grid::SetColumn(navPanel, 0);
    shell.Children().Append(navPanel);

    // ============ 右内容 ============
    auto host = ui::ctl::Grid();
    host.Background(windowBg);
    ui::ctl::Grid::SetColumn(host, 1);
    shell.Children().Append(host);

    // ============ 页面 ============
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

    auto capturePanel = MakeCapturePage();
    auto recordPanel = MakeRecordPage();

    // ============ 导航项 ============
    struct Entry
    {
        std::wstring key;
        NavItem item;
        ui::xaml::UIElement panel;
    };
    // 必须用 shared_ptr：下面的 select lambda 会被 Tapped 事件长期持有，
    // 如果直接捕获局部 vector 的地址，CreateMainWindowImpl 返回后就是悬空指针，
    // 点导航时崩在 winrt::impl::try_as_with_reason<UIElement> 里（实测 VA 0x14002A083）。
    auto entries = std::make_shared<std::vector<Entry>>();

    auto addItem = [&](std::wstring_view key, std::wstring_view label,
                       std::wstring_view glyph, ui::xaml::UIElement panel)
    {
        auto it = MakeNavItem(key, label, glyph, fg2, fg1, accent);
        itemsBox.Children().Append(it.root);
        entries->push_back(Entry{ std::wstring(key), it, panel });
    };

    addItem(L"capture", L"截图", L"\uE722", capturePanel);
    addItem(L"record", L"录屏", L"\uE714", recordPanel);
    addItem(L"settings", L"设置", L"\uE713", nullptr);   // 设置页按需新建

    // 「打开保存文件夹」不是页面，点了直接开目录
    {
        auto it = MakeNavItem(L"folder", L"打开保存文件夹", L"\uE838", fg2, fg1, accent);
        itemsBox.Children().Append(it.root);
        entries->push_back(Entry{ L"folder", it, nullptr });
    }

    // ============ 选中逻辑 ============
    // 用 shared_ptr 装一个可被多个 lambda 共享的状态
    struct State
    {
        std::wstring current;
        ui::ctl::Grid host{ nullptr };
        std::shared_ptr<std::vector<Entry>> entries;
    };
    auto state = std::make_shared<State>();
    state->host = host;
    state->entries = entries;

    auto select = [state, fg1, fg2, selBg](std::wstring const& key)
    {
        // 页面切换的淡入：不碰 Storyboard（那也要 XamlControlsResources），
        // 直接用 DispatcherQueueTimer 分几拍改 Opacity，稳定且零依赖。
        auto fade_in = [](ui::xaml::UIElement const& el)
        {
            using namespace winrt::Windows::Foundation;
            if (!el)
            {
                return;
            }
            if (!state::motion_enabled)
            {
                el.Opacity(1.0);
                return;
            }
            el.Opacity(0.0);
            auto timer = winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer(
                winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread()
                    .CreateTimer());
            timer.Interval(TimeSpan{ std::chrono::milliseconds{ 16 } });
            auto tick = std::make_shared<int>(0);
            timer.Tick([el, tick, timer](auto const&, auto const&)
            {
                *tick += 1;
                // 10 拍 * 16ms ≈ 160ms，前快后慢的缓出
                double v = (*tick) / 10.0;
                if (v >= 1.0)
                {
                    el.Opacity(1.0);
                    timer.Stop();
                    return;
                }
                el.Opacity(v * (2.0 - v));
            });
            timer.Start();
        };
        for (auto& e : *state->entries)
        {
            SetNavSelected(e.item, e.key == key, fg2, fg1, selBg);
        }
        state->current = key;

        state->host.Children().Clear();
        for (auto& e : *state->entries)
        {
            if (e.key != key)
            {
                continue;
            }
            if (e.key == L"settings")
            {
                wchar_t sbuf[8]{};
                bool noSettings =
                    ::GetEnvironmentVariableW(L"WINSNIPREC_NO_SETTINGS", sbuf, 8) > 0;
                if (noSettings)
                {
                    auto ph = ui::ctl::StackPanel();
                    ph.Padding({ ui::theme::space_32, ui::theme::space_32,
                                 ui::theme::space_32, ui::theme::space_32 });
                    ph.Children().Append(ui::Title(L"设置（占位）"));
                    state->host.Children().Append(ph);
                    fade_in(ph);
                }
                else
                {
                    auto page = MakeSettingsPage();
                    state->host.Children().Append(page);
                    fade_in(page);
                }
            }
            else if (e.panel)
            {
                state->host.Children().Append(e.panel);
                fade_in(e.panel);
            }
            break;
        }
    };

    for (auto& e : *entries)
    {
        auto key = e.key;
        e.item.root.Tapped([select, key](auto const&, auto const&)
        {
            if (key == L"folder")
            {
                ::ShellExecuteW(nullptr, L"open",
                                L"C:\\Users\\Administrator\\Videos\\录制",
                                nullptr, nullptr, SW_SHOWNORMAL);
                return;
            }
            select(key);
        });
        // 让 Border 可被命中
        e.item.root.Background(ui::Brush(winrt::Windows::UI::Colors::Transparent()));
    }

    // 默认选中「截图」；设了 WINSNIPREC_START_PAGE=settings 时直接进设置页（便于验证）
    {
        wchar_t buf[64]{};
        DWORD n = ::GetEnvironmentVariableW(L"WINSNIPREC_START_PAGE", buf, 64);
        std::wstring start = (n > 0) ? std::wstring(buf) : L"capture";
        select(start);
    }

    // 最小模式：WINSNIPREC_MINIMAL=1 时只放一个 TextBlock，用来排查崩溃
    {
        wchar_t mbuf[8]{};
        bool minimal = ::GetEnvironmentVariableW(L"WINSNIPREC_MINIMAL", mbuf, 8) > 0;
        // level 5 = 走真实布局（自建导航），只是把设置页换成占位，便于区分是导航还是设置页
        if (minimal && mbuf[0] == L'5')
        {
            minimal = false;
        }
        if (minimal)
        {
            // 分级排查：MINIMAL=1 只有文字；2 加 Grid+Rectangle；3 加 FontIcon；4 加 Border 圆角
            auto only = ui::ctl::StackPanel();
            only.Background(windowBg);
            auto t1 = ui::Title(L"最小模式");
            t1.Foreground(fg1);
            only.Children().Append(t1);

            int level = 1;
            if (mbuf[0] >= L'0' && mbuf[0] <= L'9') { level = mbuf[0] - L'0'; }

            if (level >= 2)
            {
                auto g = ui::ctl::Grid();
                g.Height(40);
                ui::ctl::ColumnDefinition c0; c0.Width(ui::xaml::GridLength{ 0, ui::xaml::GridUnitType::Auto });
                ui::ctl::ColumnDefinition c1; c1.Width(ui::xaml::GridLength{ 1, ui::xaml::GridUnitType::Star });
                g.ColumnDefinitions().Append(c0);
                g.ColumnDefinitions().Append(c1);
                auto r = ui::shapes::Rectangle();
                r.Width(3); r.Height(16); r.Fill(accent);
                ui::ctl::Grid::SetColumn(r, 0);
                g.Children().Append(r);
                auto lbl = ui::Body(L"Grid + Rectangle");
                lbl.Foreground(fg1);
                ui::ctl::Grid::SetColumn(lbl, 1);
                g.Children().Append(lbl);
                only.Children().Append(g);
            }

            if (level >= 3)
            {
                auto ic = ui::ctl::FontIcon();
                ic.Glyph(L"\uE722");
                ic.FontFamily(ui::media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
                ic.FontSize(ui::theme::icon_standard);
                ic.Foreground(fg2);
                only.Children().Append(ic);
            }

            if (level >= 6)
            {
                auto tb = ui::ctl::TextBox();
                tb.Text(L"https://ghfast.top/");
                tb.PlaceholderText(L"输入镜像地址");
                tb.Height(ui::theme::control_height);
                tb.Width(240);
                only.Children().Append(tb);
            }

            if (level >= 4)
            {
                auto bd = ui::ctl::Border();
                bd.CornerRadius({ 4, 4, 4, 4 });
                bd.Background(ui::Brush(c.card_bg));
                bd.Height(40);
                bd.Child(ui::Body(L"Border + CornerRadius"));
                only.Children().Append(bd);
            }

            shell = ui::ctl::Grid();
            shell.Background(windowBg);
            shell.Children().Append(only);
            printf("[shell] MINIMAL mode level=%d\n", level);
            fflush(stdout);
        }
    }

    // ============ 窗口 ============
    winrt::Microsoft::UI::Xaml::Window window;
    window.Title(L"WinSnipRec");
    window.Content(shell);

    if (auto aw = window.AppWindow())
    {
        aw.Resize({ 1100, 780 });
        aw.Title(L"WinSnipRec — WinUI 3 骨架");

        // 托盘最小化：Window.Closed 不可取消，但 AppWindow.Closing 可以。
        // 开「最小化到托盘」时拦下关闭，把窗口隐藏起来，进程继续跑。
        aw.Closing([](winrt::Microsoft::UI::Windowing::AppWindow const& sender,
                      winrt::Microsoft::UI::Windowing::AppWindowClosingEventArgs const& args)
        {
            if (!settings().minimize_to_tray)
            {
                return;
            }
            args.Cancel(true);
            sender.Hide();
            printf("[shell] 已最小化到托盘（托盘图标可唤回）\n");
            fflush(stdout);
        });
    }
    window.Activate();
    g_window = window;
    state::main_window = window;
    state::motion_enabled = settings().animations;

    // ============ 全局热键 ============
    // 热键回调跑在热键线程，调的都是不碰 UI 的动作，所以安全
    static HotkeyManager hotkeys;
    if (hotkeys.start())
    {
        auto& cfg2 = settings();
        // 每个动作给一组候选，按顺序试 —— 和 Python 版的回退链一致。
        // 系统自带的 Win+Shift+S / Win+Shift+R 基本一定被 Windows 占着。
        std::vector<HotkeyManager::Binding> binds = {
            { 1, { cfg2.hotkey_snip, L"Ctrl+Alt+S", L"Ctrl+Shift+S", L"Alt+F9" },
              [] { auto r = actions::capture_once(); printf("[hotkey] %ls\n", r.message.c_str()); fflush(stdout); } },
            { 2, { cfg2.hotkey_record, L"Ctrl+Alt+R", L"Ctrl+Shift+R", L"Alt+F10" },
              [] { auto r = actions::start_recording(); printf("[hotkey] %ls\n", r.message.c_str()); fflush(stdout); } },
            { 3, { cfg2.hotkey_pause, L"Ctrl+Alt+P", L"Alt+F11" },
              [] { auto r = actions::toggle_pause(); printf("[hotkey] %ls\n", r.message.c_str()); fflush(stdout); } },
            { 4, { cfg2.hotkey_stop, L"Ctrl+Alt+Q", L"Alt+F12" },
              [] { auto r = actions::stop_recording(); printf("[hotkey] %ls\n", r.message.c_str()); fflush(stdout); } },
        };
        int n = hotkeys.bind(binds);
        state::hotkey_ok = n;
        state::hotkey_total = static_cast<int>(binds.size());
        state::hotkey_failed = hotkeys.failed();

        printf("[shell] hotkeys registered %d/%d\n", n, state::hotkey_total);
        for (auto const& [wanted, actual] : hotkeys.resolved())
        {
            if (wanted != actual)
            {
                wprintf(L"[shell]   回退: %ls 不可用，改用 %ls\n",
                        wanted.c_str(), actual.c_str());
            }
        }
        for (auto const& f : state::hotkey_failed)
        {
            wprintf(L"[shell]   全部候选都失败: %ls\n", f.c_str());
        }
        fflush(stdout);
    }
    else
    {
        printf("[shell] hotkey thread failed to start\n");
        fflush(stdout);
    }

    // ============ 托盘 ============
    static TrayIcon tray;
    tray.set_callbacks(TrayIcon::Callbacks{
        [] { if (auto w = g_window) { w.Activate(); } },
        [] { actions::capture_once(); },
        [] { actions::start_recording(); },
        [] { actions::toggle_pause(); },
        [] { actions::stop_recording(); },
        [] { ::PostQuitMessage(0); } });
    bool trayOk = tray.start(L"WinSnipRec");
    printf("[shell] tray icon: %s\n", trayOk ? "ok" : "failed");
    fflush(stdout);

    // 热键没全注册上时，托盘弹个气泡说清楚 —— 否则用户按了没反应也不知道为什么
    if (trayOk && state::hotkey_ok < state::hotkey_total)
    {
        std::wstring detail;
        for (auto const& f : state::hotkey_failed)
        {
            if (!detail.empty()) { detail += L"、"; }
            detail += f;
        }
        wchar_t title[128]{};
        swprintf_s(title, L"热键只注册上 %d/%d", state::hotkey_ok, state::hotkey_total);
        tray.notify(title, detail + L" 被其它程序占用，可在设置里改键位");
    }
}

}  // namespace detail

inline void CreateMainWindow()
{
    detail::CreateMainWindowImpl();
}

inline winrt::Microsoft::UI::Xaml::Window& LastWindow()
{
    return g_window;
}

}  // namespace app
