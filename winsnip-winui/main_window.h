// main_window.h —— 主窗口
//
// 布局照 Python 版 winsnip/ui/main_window.py 的 _build()：
//
//   ┌──────────────────────────────────────────┐
//   │ TitleBar  截图工具            ─  □  ✕   │  44px
//   ├──────────────────────────────────────────┤
//   │ [新建] [截图|录屏] [形状▾] [音频▾]    [⋯] │  56px
//   ├──────────────────────────────────────────┤
//   │                                          │
//   │            快捷键提示（居中）              │  弹性
//   │                                          │
//   └──────────────────────────────────────────┘
//
// 窗口 620×287（= CARD_WIDTH × CARD_HEIGHT），最小尺寸同。
// 设置是独立的 Window，不在主界面里占位置 —— 和 Python 版一致。
#pragma once

#include <shellapi.h>

#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "actions.h"
#include "capture_page.h"
#include "command_bar.h"
#include "config.h"
#include "hotkeys.h"
#include "pipe_client.h"
#include "popup_menu.h"
#include "settings_page.h"
#include "title_bar.h"
#include "tray.h"
#include "ui.h"
#include "ui_state.h"

namespace app
{

inline winrt::Microsoft::UI::Xaml::Window g_window{ nullptr };

namespace detail
{

// 主界面的可变状态（菜单回调要读要写，用 shared_ptr 共享）
struct MainState
{
    std::wstring mode = L"camera";   // camera | video
    std::wstring shape = L"rectangle";
    winrt::Microsoft::UI::Xaml::Window window{ nullptr };
    ui::ctl::TextBlock hint_line1{ nullptr };
    ui::ctl::TextBlock hint_line2{ nullptr };
    Segmented segmented;
    ui::ctl::Border shape_button{ nullptr };
    ui::ctl::Border audio_button{ nullptr };
};

// 形状的图标码位（Segoe Fluent Icons）
inline std::wstring_view shape_glyph(std::wstring const& shape)
{
    if (shape == L"window") { return L"\uE737"; }       // Window
    if (shape == L"fullscreen") { return L"\uE740"; }   // FullScreen
    if (shape == L"freeform") { return L"\uE7C5"; }     // FreeForm
    return L"\uE7C4";                                   // Rectangle
}

// 音频图标
inline std::wstring_view audio_glyph(bool mic_on, bool loop_on)
{
    if (mic_on || loop_on) { return L"\uE720"; }   // Microphone
    return L"\uE720";
}

// 弹设置窗口
inline void open_settings_window(winrt::Microsoft::UI::Xaml::Window const& owner)
{
    winrt::Microsoft::UI::Xaml::Window w;
    w.Title(L"设置");
    auto page = MakeSettingsPage();
    w.Content(page);
    if (auto aw = w.AppWindow())
    {
        aw.Resize({ 900, 720 });
    }
    w.Activate();
    // 让独立窗口活到进程结束（和主窗口一样，需要有人持有）
    static std::vector<winrt::Microsoft::UI::Xaml::Window> keep;
    keep.push_back(w);
}

inline std::wstring shape_label(std::wstring const& s)
{
    if (s == L"window") { return L"窗口"; }
    if (s == L"fullscreen") { return L"全屏"; }
    if (s == L"freeform") { return L"自由形状"; }
    return L"矩形";
}

inline void CreateMainWindowImpl()
{
    auto c = ui::theme::dark();
    auto fg1 = ui::Brush(c.text_primary);
    auto fg2 = ui::Brush(c.text_secondary);
    auto accent = ui::Brush(c.accent);
    auto windowBg = ui::Brush(c.window_bg);
    auto hoverBg = ui::Brush(ui::theme::rgb(0x3A, 0x3A, 0x3A));

    auto st = std::make_shared<MainState>();
    st->mode = settings().last_mode == L"video" ? L"video" : L"camera";
    st->shape = settings().last_shape.empty() ? L"rectangle" : settings().last_shape;

    // ============ 根：标题栏 / 命令栏 / 提示区 ============
    auto root = ui::ctl::Grid();
    root.Background(windowBg);

    ui::xaml::GridLength autoL{ 0, ui::xaml::GridUnitType::Auto };
    ui::xaml::GridLength starL{ 1, ui::xaml::GridUnitType::Star };
    ui::ctl::RowDefinition r0; r0.Height(ui::xaml::GridLength{ 44, ui::xaml::GridUnitType::Pixel });
    ui::ctl::RowDefinition r1; r1.Height(ui::xaml::GridLength{ 56, ui::xaml::GridUnitType::Pixel });
    ui::ctl::RowDefinition r2; r2.Height(starL);
    root.RowDefinitions().Append(r0);
    root.RowDefinitions().Append(r1);
    root.RowDefinitions().Append(r2);

    // ---- 标题栏 ----
    auto close_hover = ui::theme::rgb(0xC4, 0x2B, 0x1C);   // Windows 的关闭按钮红
    auto tb = MakeTitleBar(
        L"截图工具", L"\uE722", c.text_primary,
        ui::theme::rgb(0x3A, 0x3A, 0x3A), close_hover,
        [st] {
            // 最小化：托盘最小化开着就隐藏，否则正常最小化
            if (auto w = st->window)
            {
                if (settings().minimize_to_tray)
                {
                    if (auto aw = w.AppWindow()) { aw.Hide(); }
                }
                else if (auto aw = w.AppWindow())
                {
                    // 用 min 的方式：交给系统
                    ::ShowWindow(hwnd_of(w), SW_MINIMIZE);
                }
            }
        },
        [st] {
            if (auto w = st->window)
            {
                if (auto aw = w.AppWindow())
                {
                    if (aw.Presenter().Kind()
                        == winrt::Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen)
                    {
                        aw.SetPresenter(
                            winrt::Microsoft::UI::Windowing::OverlappedPresenter::Create());
                    }
                    else
                    {
                        // 最大化：用 OverlappedPresenter
                        if (auto p = aw.Presenter()
                                          .try_as<winrt::Microsoft::UI::Windowing::OverlappedPresenter>())
                        {
                            p.Maximize();
                        }
                    }
                }
            }
        },
        [st] {
            // 关闭：托盘最小化开着就隐藏，否则真退
            if (auto w = st->window)
            {
                if (settings().minimize_to_tray)
                {
                    if (auto aw = w.AppWindow()) { aw.Hide(); }
                }
                else
                {
                    if (auto aw = w.AppWindow()) { aw.Destroy(); }
                }
            }
        });
    ui::ctl::Grid::SetRow(tb.root, 0);
    root.Children().Append(tb.root);

    // ---- 命令栏 ----
    auto mode_changed = [st, fg1, fg2](int index)
    {
        st->mode = (index == 1) ? L"video" : L"camera";
        settings().last_mode = st->mode;
        settings().save();
        // 更新提示文字
        if (st->hint_line1 && st->hint_line2)
        {
            auto& cfg = settings();
            if (st->mode == L"video")
            {
                st->hint_line1.Text(L"按下 " + cfg.hotkey_record + L" 开始录屏");
                st->hint_line2.Text(L"也可以点「新建」后框选区域");
            }
            else
            {
                st->hint_line1.Text(L"按下 " + cfg.hotkey_snip + L" 开始截图");
                st->hint_line2.Text(L"也可以点「新建」后框选区域");
            }
        }
    };

    auto on_new = [st] {
        auto r = (st->mode == L"video") ? actions::start_recording()
                                        : actions::capture_once();
        printf("[main] %ls\n", r.message.c_str());
        fflush(stdout);
    };

    auto on_shape = [st, fg1, fg2] {
        auto hwnd = hwnd_of(st->window);
        if (!hwnd) { return; }
        // 在鼠标位置弹出（绝对不能用 (0,0)，见 popup_menu.h 注释）
        POINT pt{};
        ::GetCursorPos(&pt);

        std::vector<MenuItem> items;
        int id = 1;
        for (auto const& [key, label] : std::vector<std::pair<std::wstring, std::wstring>>{
                 { L"rectangle", L"矩形" },
                 { L"window", L"窗口" },
                 { L"fullscreen", L"全屏" },
                 { L"freeform", L"自由形状" } })
        {
            items.push_back(MenuItem{ id++, label, key == st->shape, false, true });
        }
        int picked = show_popup_menu(hwnd, pt.x, pt.y, items);
        if (picked <= 0) { return; }
        st->shape = items[picked - 1].label == L"矩形"     ? L"rectangle"
                    : items[picked - 1].label == L"窗口"   ? L"window"
                    : items[picked - 1].label == L"全屏"   ? L"fullscreen"
                                                            : L"freeform";
        settings().last_shape = st->shape;
        settings().save();
        // 换图标
        if (auto child = st->shape_button.Child())
        {
            if (auto row = child.try_as<ui::ctl::StackPanel>())
            {
                if (auto first = row.Children().GetAt(0).try_as<ui::ctl::FontIcon>())
                {
                    first.Glyph(winrt::hstring(shape_glyph(st->shape)));
                }
            }
        }
    };

    auto on_audio = [st] {
        auto hwnd = hwnd_of(st->window);
        if (!hwnd) { return; }
        POINT pt{};
        ::GetCursorPos(&pt);
        auto& cfg = settings();
        std::vector<MenuItem> items = {
            MenuItem{ 1, L"麦克风", cfg.mic_enabled, false, true },
            MenuItem{ 2, L"系统声音", cfg.system_audio, false, true },
            MenuItem{ 0, L"", false, true, false },
            MenuItem{ 3, L"都不录", !cfg.mic_enabled && !cfg.system_audio, false, true },
        };
        int picked = show_popup_menu(hwnd, pt.x, pt.y, items);
        if (picked <= 0) { return; }
        if (picked == 1) { cfg.mic_enabled = !cfg.mic_enabled; }
        if (picked == 2) { cfg.system_audio = !cfg.system_audio; }
        if (picked == 3) { cfg.mic_enabled = false; cfg.system_audio = false; }
        cfg.save();
    };

    auto on_more = [st] {
        auto hwnd = hwnd_of(st->window);
        if (!hwnd) { return; }
        POINT pt{};
        ::GetCursorPos(&pt);
        auto& cfg = settings();
        std::vector<MenuItem> items = {
            MenuItem{ 1, L"设置…", false, false, true },
            MenuItem{ 2, L"打开保存文件夹", false, false, true },
            MenuItem{ 3, L"开机自动启动", false, false, true },
            MenuItem{ 0, L"", false, true, false },
            MenuItem{ 4, L"关于", false, false, true },
            MenuItem{ 5, L"退出", false, false, true },
        };
        int picked = show_popup_menu(hwnd, pt.x, pt.y, items);
        if (picked <= 0) { return; }
        switch (picked)
        {
        case 1: open_settings_window(st->window); break;
        case 2:
            ::ShellExecuteW(nullptr, L"open", cfg.image_dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case 3:
            printf("[main] 开机自启：和 Python 版共用同一个注册表项，此处暂未接\n");
            fflush(stdout);
            break;
        case 4:
            ::MessageBoxW(hwnd,
                          L"WinSnipRec（C++/WinUI 3 原型）\n\n"
                          L"界面按 Python 版主界面的布局重建：\n"
                          L"标题栏 44px + 命令栏 56px + 提示区。\n"
                          L"设置复用同一份 settings.json。",
                          L"关于", MB_OK | MB_ICONINFORMATION);
            break;
        case 5:
            if (auto aw = st->window.AppWindow()) { aw.Destroy(); }
            break;
        default: break;
        }
    };

    auto cmd = MakeCommandBar(
        st->mode == L"video" ? 1 : 0,
        shape_glyph(st->shape),
        audio_glyph(settings().mic_enabled, settings().system_audio),
        c.text_primary, c.text_secondary, c.accent, ui::theme::rgb(0x3A, 0x3A, 0x3A),
        on_new, mode_changed, on_shape, on_audio, on_more);
    st->segmented = cmd.segmented;
    st->shape_button = cmd.shape_button;
    st->audio_button = cmd.audio_button;
    ui::ctl::Grid::SetRow(cmd.root, 1);
    root.Children().Append(cmd.root);

    // ---- 提示区 ----
    auto content = ui::ctl::Grid();
    content.Padding({ 24, 0, 24, 20 });

    auto hintBox = ui::ctl::StackPanel();
    hintBox.Spacing(6);
    hintBox.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
    hintBox.VerticalAlignment(ui::xaml::VerticalAlignment::Center);

    auto& cfg0 = settings();
    auto line1 = ui::Text(st->mode == L"video"
                              ? L"按下 " + cfg0.hotkey_record + L" 开始录屏"
                              : L"按下 " + cfg0.hotkey_snip + L" 开始截图",
                          20, 600);
    line1.Foreground(fg1);
    line1.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
    hintBox.Children().Append(line1);
    st->hint_line1 = line1;

    auto line2 = ui::Text(L"也可以点「新建」后框选区域", 12, 400);
    line2.Foreground(fg2);
    line2.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
    hintBox.Children().Append(line2);
    st->hint_line2 = line2;

    content.Children().Append(hintBox);
    ui::ctl::Grid::SetRow(content, 2);
    root.Children().Append(content);

    // ============ 窗口 ============
    winrt::Microsoft::UI::Xaml::Window window;
    window.Title(L"截图工具");
    window.Content(root);

    if (auto aw = window.AppWindow())
    {
        // 620×287，照 CARD_WIDTH / CARD_HEIGHT
        aw.Resize({ 620, 287 });

        // 内容延伸到标题栏，拖动交给系统托管。
        // 注意 ExtendsContentIntoTitleBar 在 AppWindow.TitleBar 上，
        // SetTitleBar（指定拖动区）在 Window 上。
        if (auto tb2 = aw.TitleBar())
        {
            tb2.ExtendsContentIntoTitleBar(true);
        }
        window.SetTitleBar(tb.drag_area);

        // 托盘最小化：Window.Closed 不可取消，AppWindow.Closing 可以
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

    st->window = window;
    window.Activate();

    // ============ 全局热键 ============
    static HotkeyManager hotkeys;
    if (hotkeys.start())
    {
        auto& cfg2 = settings();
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

    // ============ 托盘 ============
    static TrayIcon tray;
    tray.set_callbacks(TrayIcon::Callbacks{
        [] { if (auto w = g_window) { w.Activate(); } },
        [] { actions::capture_once(); },
        [] { actions::start_recording(); },
        [] { actions::toggle_pause(); },
        [] { actions::stop_recording(); },
        [] { ::PostQuitMessage(0); } });
    bool trayOk = tray.start(L"截图工具");
    printf("[shell] tray icon: %s\n", trayOk ? "ok" : "failed");
    fflush(stdout);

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
