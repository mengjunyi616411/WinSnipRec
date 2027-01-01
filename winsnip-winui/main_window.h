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
#ifdef GetCurrentTime
#undef GetCurrentTime
#endif
#include <winrt/Microsoft.UI.Xaml.Media.Animation.h>

#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "actions.h"
#include "command_bar.h"
#include "config.h"
#include "fluent_menu.h"
#include "ghost_minimize.h"
#include "hotkey_hint.h"
#include "i18n.h"
#include "hotkeys.h"
#include "pipe_client.h"
#include "recorder_service.h"
#include "reveal_overlay.h"
#include "popup_menu.h"
#include "settings_page.h"
#include "startup.h"
#include "title_bar.h"
#include "tray.h"
#include "ui.h"
#include "vector_icons.h"
#include "ui_state.h"

namespace app
{

inline winrt::Microsoft::UI::Xaml::Window g_window{ nullptr };
// 主窗口被重建时通知宿主（shell.cpp 里的 App 成员持有窗口）
inline std::function<void(winrt::Microsoft::UI::Xaml::Window const&)> g_main_window_holder_changed;
// 重建主窗口时临时跳过「关闭 = 最小化到托盘」的拦截
inline bool g_rebuilding_main = false;
// 自测用：触发设置窗口里「主题/语言改变」的同一条刷新回调
inline std::function<void()> g_test_settings_refresh;

namespace detail
{

// 把动作排到主窗口 UI 线程执行。
// 截图完成后会弹 WinUI 预览窗口（show_preview_window），它必须在 UI 线程；
// 热键、托盘回调都在别的线程，不能直接调 capture_once()。
inline void post_to_ui(std::function<void()> fn)
{
    if (auto w = g_window)
    {
        if (auto dq = w.DispatcherQueue())
        {
            dq.TryEnqueue([fn = std::move(fn)]() { fn(); });
            return;
        }
    }
    fn();
}

// 主界面的可变状态（菜单回调要读要写，用 shared_ptr 共享）
struct MainState
{
    std::wstring mode = L"camera";   // camera | video
    std::wstring shape = L"rectangle";
    winrt::Microsoft::UI::Xaml::Window window{ nullptr };
    HotkeyHint hint;
    // 菜单浮层：铺满窗口的 Grid，平时 Collapsed，点菜单时把 FluentMenu 塞进来
    ui::ctl::Grid menu_layer{ nullptr };
    Segmented segmented;
    ui::ctl::Border shape_button{ nullptr };
    ui::ctl::Border audio_button{ nullptr };
    ui::ctl::Border more_button{ nullptr };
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

// 给窗口加 DWM 圆角（Win11 的 Fluent 圆角）
inline void apply_round_corners(winrt::Microsoft::UI::Xaml::Window const& w)
{
    HWND hwnd = hwnd_of(w);
    if (!hwnd)
    {
        return;
    }
    // DWMWA_WINDOW_CORNER_PREFERENCE = 33, DWMWCP_ROUND = 2
    constexpr DWORD kCornerPreference = 33;
    constexpr int kRound = 2;
    int value = kRound;
    auto dwm = ::LoadLibraryW(L"dwmapi.dll");
    if (!dwm)
    {
        return;
    }
    using PfnSet = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    auto fn = reinterpret_cast<PfnSet>(::GetProcAddress(dwm, "DwmSetWindowAttribute"));
    if (fn)
    {
        fn(hwnd, kCornerPreference, &value, sizeof(value));
    }
}

// 切换主题 / 语言后重建整个界面（定义在文件后面）
inline void RebuildMainWindowForAppearance();

// 弹设置窗口：自绘标题栏 + 圆角，和主窗口同一套视觉
inline void open_settings_window(winrt::Microsoft::UI::Xaml::Window const& owner)
{
    auto c = appearance::colors();

    auto root = ui::ctl::Grid();
    root.RequestedTheme(appearance::element_theme());
    root.Background(ui::Brush(c.window_bg));

    ui::ctl::RowDefinition r0;
    r0.Height(ui::xaml::GridLength{ 44, ui::xaml::GridUnitType::Pixel });
    ui::ctl::RowDefinition r1;
    r1.Height(ui::xaml::GridLength{ 1, ui::xaml::GridUnitType::Star });
    root.RowDefinitions().Append(r0);
    root.RowDefinitions().Append(r1);

    winrt::Microsoft::UI::Xaml::Window w;
    w.Title(winrt::hstring(app::i18n::t(L"设置")));

    auto close_hover = ui::theme::rgb(0xC4, 0x2B, 0x1C);
    auto tb = MakeTitleBar(
        L"设置", L"", c.text_primary,
        c.control_bg_hover, close_hover,
        [&w] { if (auto aw = w.AppWindow()) { ::ShowWindow(hwnd_of(w), SW_MINIMIZE); } },
        [] {},
        [&w] { if (auto aw = w.AppWindow()) { aw.Destroy(); } },
        /*show_buttons=*/false);
    ui::ctl::Grid::SetRow(tb.root, 0);
    root.Children().Append(tb.root);

    // 主题 / 语言改动后：关掉旧设置窗、重建主界面、再开新设置窗。
    // 用 DispatcherQueue 延迟到本次 SelectionChanged 返回之后，
    // 避免在事件处理中断掉自己的控件树。
    auto weak_window = winrt::make_weak(w);
    auto dq = w.DispatcherQueue();
    std::function<void()> on_refresh = [weak_window, dq]
    {
        dq.TryEnqueue([weak_window]
        {
            if (auto old = weak_window.get())
            {
                if (auto aw = old.AppWindow()) { aw.Destroy(); }
            }
            RebuildMainWindowForAppearance();
            if (g_window) { open_settings_window(g_window); }
        });
    };
    g_test_settings_refresh = on_refresh;
    // 自绘下拉框的浮层容器：铺满整个窗口（标题栏 + 页面），最后加到 root 才在最上层
    auto dropdown_layer = ui::ctl::Grid();
    dropdown_layer.Visibility(ui::xaml::Visibility::Collapsed);
    ui::DropdownHost dropdown_host{ root, dropdown_layer };
    auto page = MakeSettingsPage(on_refresh, dropdown_host);
    ui::ctl::Grid::SetRow(page, 1);
    root.Children().Append(page);
    ui::ctl::Grid::SetRowSpan(dropdown_layer, 2);
    root.Children().Append(dropdown_layer);

    // 主题 / 语言切换会重建设置窗口；新窗口从透明淡入并上移 6px，避免生硬跳变
    const bool fade_in = app::settings().animations;
    auto fade_shift = ui::xaml::Media::TranslateTransform();
    if (fade_in)
    {
        root.Opacity(0.0);
        fade_shift.Y(6.0);
        root.RenderTransform(fade_shift);
    }
    w.SystemBackdrop(nullptr);
    w.Content(root);
    if (auto aw = w.AppWindow())
    {
        aw.Resize({ 900, 720 });
        if (auto tb2 = aw.TitleBar())
        {
            tb2.ExtendsContentIntoTitleBar(true);
            tb2.ButtonBackgroundColor(winrt::Windows::UI::Colors::Transparent());
            tb2.ButtonForegroundColor(c.text_primary);
            tb2.ButtonHoverBackgroundColor(c.control_bg_hover);
            tb2.ButtonPressedBackgroundColor(c.control_bg_pressed);
            tb2.BackgroundColor(winrt::Windows::UI::Colors::Transparent());
        }
    }
    w.SetTitleBar(tb.drag_area);

    apply_round_corners(w);
    w.Activate();

    if (fade_in)
    {
        using namespace winrt::Microsoft::UI::Xaml::Media::Animation;
        auto ease = CubicEase();
        ease.EasingMode(EasingMode::EaseOut);
        auto dur = winrt::Microsoft::UI::Xaml::DurationHelper::FromTimeSpan(winrt::Windows::Foundation::TimeSpan{
            std::chrono::milliseconds{ 240 } });

        // 透明度和 Y 位移都是独立动画：由合成线程按真实时钟播放，
        // 不会因为 UI 线程正在初始化 / 布局新窗口而拖长或停在半透明中间态。
        auto sb = Storyboard();
        {
            auto fadeAnim = DoubleAnimation();
            fadeAnim.From(0.0);
            fadeAnim.To(1.0);
            fadeAnim.Duration(dur);
            fadeAnim.EasingFunction(ease);
            Storyboard::SetTarget(fadeAnim, root);
            Storyboard::SetTargetProperty(fadeAnim, L"Opacity");
            sb.Children().Append(fadeAnim);
        }
        {
            auto slideAnim = DoubleAnimation();
            slideAnim.From(6.0);
            slideAnim.To(0.0);
            slideAnim.Duration(dur);
            slideAnim.EasingFunction(ease);
            Storyboard::SetTarget(slideAnim, fade_shift);
            Storyboard::SetTargetProperty(slideAnim, L"Y");
            sb.Children().Append(slideAnim);
        }

        // Storyboard 需要有人持有到播放结束；Completed 后从 active 里移除，避免越积越多
        static int next_sb_id = 1;
        const int sb_id = next_sb_id++;
        auto active = std::make_shared<std::vector<std::pair<int, Storyboard>>>();
        sb.Completed([active, sb_id](
                         winrt::Windows::Foundation::IInspectable const&,
                         winrt::Windows::Foundation::IInspectable const&)
        {
            for (auto it = active->begin(); it != active->end(); ++it)
            {
                if (it->first == sb_id)
                {
                    active->erase(it);
                    break;
                }
            }
        });
        active->push_back({ sb_id, sb });
        sb.Begin();
    }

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

// 'Win+Shift+R' -> '{win} + Shift + R'，Windows 键显示成四格 logo
inline std::wstring hotkey_display(std::wstring const& spec)
{
    std::wstring out;
    std::wstring cur;
    auto flush = [&]
    {
        while (!cur.empty() && (cur.front() == L' ' || cur.front() == L'\t'))
        {
            cur.erase(cur.begin());
        }
        while (!cur.empty() && (cur.back() == L' ' || cur.back() == L'\t'))
        {
            cur.pop_back();
        }
        if (cur.empty()) { return; }
        std::wstring lower;
        for (wchar_t ch : cur) { lower += static_cast<wchar_t>(towlower(ch)); }
        std::wstring shown = cur;
        if (lower == L"win" || lower == L"windows" || lower == L"super" || lower == L"meta")
        {
            shown = L"{win}";
        }
        else if (lower == L"ctrl" || lower == L"control") { shown = L"Ctrl"; }
        else if (lower == L"shift") { shown = L"Shift"; }
        else if (lower == L"alt") { shown = L"Alt"; }
        if (!out.empty()) { out += L" + "; }
        out += shown;
        cur.clear();
    };
    for (wchar_t ch : spec)
    {
        if (ch == L'+' || ch == L'-') { flush(); }
        else { cur += ch; }
    }
    flush();
    return out.empty() ? spec : out;
}

// 主界面提示：照 Python 版「按 {0} 开始截图」模板，{0} 是热键的显示形式
inline std::wstring main_hint_text(bool video)
{
    auto const& cfg = settings();
    auto tmpl = i18n::t(video ? L"按 {0} 开始录屏" : L"按 {0} 开始截图");
    auto key = hotkey_display(video ? cfg.hotkey_record : cfg.hotkey_snip);
    auto pos = tmpl.find(L"{0}");
    if (pos != std::wstring::npos)
    {
        tmpl.replace(pos, 3, key);
    }
    else
    {
        tmpl += L" " + key;
    }
    return tmpl;
}

inline void CreateMainWindowImpl()
{
    auto c = appearance::colors();
    auto fg1 = ui::Brush(c.text_primary);
    auto fg2 = ui::Brush(c.text_secondary);
    auto accent = ui::Brush(c.accent);
    auto windowBg = ui::Brush(c.window_bg);
    auto hoverBg = ui::Brush(c.control_bg_hover);

    auto st = std::make_shared<MainState>();
    st->mode = settings().last_mode == L"video" ? L"video" : L"camera";
    st->shape = settings().last_shape.empty() ? L"rectangle" : settings().last_shape;

    // ============ 根：标题栏 / 命令栏 / 提示区 ============
    auto root = ui::ctl::Grid();
    root.RequestedTheme(appearance::element_theme());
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
        app::i18n::t(L"截图工具").c_str(), L"\uE722", c.text_primary,
        c.control_bg_hover, close_hover,
        [st] {
            // 最小化：托盘最小化开着就隐藏，否则正常最小化
            if (auto w = st->window)
            {
                if (settings().minimize_to_tray)
                {
                    // 先播幽灵最小化动画，再隐藏到托盘
                    if (settings().minimize_animation != L"native")
                    {
                        minimize_with_ghost(hwnd_of(w));
                    }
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
                    // 先播幽灵最小化动画，再隐藏到托盘
                    if (settings().minimize_animation != L"native")
                    {
                        minimize_with_ghost(hwnd_of(w));
                    }
                    if (auto aw = w.AppWindow()) { aw.Hide(); }
                }
                else
                {
                    if (auto aw = w.AppWindow()) { aw.Destroy(); }
                }
            }
        },
        /*show_buttons=*/false);   // 用系统 caption 按钮，配色由下面 AppWindowTitleBar 调
    ui::ctl::Grid::SetRow(tb.root, 0);
    root.Children().Append(tb.root);

    // ---- 命令栏 ----
    auto mode_changed = [st, fg1, fg2](int index)
    {
        st->mode = (index == 1) ? L"video" : L"camera";
        settings().last_mode = st->mode;
        settings().save();
        // 更新提示：排到 Tapped 事件返回之后再重建文本，
        // 不在事件分发过程中清空/重建子元素。
        post_to_ui([st] {
            st->hint.set_hint(main_hint_text(st->mode == L"video"), L"");
        });
    };

    auto on_new = [st] {
        // 不在 Tapped 处理函数里直接阻塞/建新窗口：排到消息循环下一拍
        post_to_ui([st] {
            auto r = (st->mode == L"video") ? actions::start_recording()
                                            : actions::capture_once();
            printf("[main] %ls\n", r.message.c_str());
            fflush(stdout);
        });
    };

    // 弹自绘菜单。
    // anchor：从哪个按钮弹出（拿它的位置和尺寸算菜单位置）
    // right_align：true 让面板右边缘对齐按钮右边缘（最右的「⋯」用）
    auto popup_menu = [st, c, root](
                          ui::ctl::Border anchor,
                          bool right_align,
                          std::vector<MenuEntry> entries)
    {
        if (!st->menu_layer || !anchor)
        {
            return;
        }
        auto layer = st->menu_layer;
        layer.Children().Clear();

        auto menu = FluentMenu::Make(
            std::move(entries),
            c.flyout_bg,
            c.text_primary,
            c.text_disabled,
            c.accent,
            appearance::is_dark() ? ui::theme::rgb(0xFF, 0xFF, 0xFF)
                                  : ui::theme::rgb(0x00, 0x00, 0x00),
            c.separator,
            [layer]
            {
                layer.Children().Clear();
                layer.Visibility(ui::xaml::Visibility::Collapsed);
            });
        layer.Children().Append(menu.overlay());
        layer.Visibility(ui::xaml::Visibility::Visible);

        // 按钮在 root 坐标系里的位置
        auto root_el = root;
        double ax = 0, ay = 0, aw = 0, ah = 0;
        if (auto fe = anchor.try_as<ui::xaml::FrameworkElement>())
        {
            aw = fe.ActualWidth();
            ah = fe.ActualHeight();
            auto pt = fe.TransformToVisual(root_el).TransformPoint({ 0, 0 });
            ax = pt.X;
            ay = pt.Y;
        }
        menu.place_at(ax, ay, aw, ah, 620.0, 287.0, right_align);
    };

    auto on_shape = [st, fg1, fg2, popup_menu] {
        std::vector<MenuEntry> items;
        for (auto const& [key, label, glyph] :
             std::vector<std::tuple<std::wstring, std::wstring, std::wstring>>{
                 { L"rectangle", app::i18n::t(L"矩形"),     L"\uE7C4" },
                 { L"window",    app::i18n::t(L"窗口"),     L"\uE737" },
                 { L"fullscreen", app::i18n::t(L"全屏"),    L"\uE740" },
                 { L"freeform",  app::i18n::t(L"自由形状"), L"\uE7C5" } })
        {
            MenuEntry e;
            e.label = label;
            e.glyph = glyph;
            e.checked = (key == st->shape);
            e.radio = true;          // 单选组：不画对号，只画左蓝条
            e.on_activate = [st, key] {
                st->shape = key;
                settings().last_shape = key;
                settings().save();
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
            items.push_back(e);
        }
        popup_menu(st->shape_button, /*right_align=*/false, std::move(items));
    };

    auto on_audio = [st, popup_menu] {
        auto& cfg = settings();
        std::vector<MenuEntry> items;

        MenuEntry mic;
        mic.label = app::i18n::t(L"麦克风");
        mic.glyph = L"\uE720";
        mic.checked = cfg.mic_enabled;
        mic.on_activate = [] {
            auto& c2 = settings();
            c2.mic_enabled = !c2.mic_enabled;
            c2.save();
        };
        items.push_back(mic);

        MenuEntry loop;
        loop.label = app::i18n::t(L"系统声音");
        loop.glyph = L"\uE767";
        loop.checked = cfg.system_audio;
        loop.on_activate = [] {
            auto& c2 = settings();
            c2.system_audio = !c2.system_audio;
            c2.save();
        };
        items.push_back(loop);

        MenuEntry sep;
        sep.separator = true;
        items.push_back(sep);

        MenuEntry none;
        none.label = app::i18n::t(L"都不录");
        none.checked = (!cfg.mic_enabled && !cfg.system_audio);
        none.radio = true;
        none.on_activate = [] {
            auto& c2 = settings();
            c2.mic_enabled = false;
            c2.system_audio = false;
            c2.save();
        };
        items.push_back(none);

        popup_menu(st->audio_button, /*right_align=*/false, std::move(items));
    };

    auto on_more = [st, popup_menu] {
        auto& cfg = settings();
        std::vector<MenuEntry> items;

        MenuEntry settings_e;
        settings_e.label = app::i18n::t(L"设置…");
        settings_e.glyph = L"\uE713";
        settings_e.on_activate = [st] { open_settings_window(st->window); };
        items.push_back(settings_e);

        MenuEntry folder;
        folder.label = app::i18n::t(L"打开保存文件夹");
        folder.glyph = L"\uE838";
        folder.on_activate = [] {
            ::ShellExecuteW(nullptr, L"open", settings().image_dir.c_str(),
                            nullptr, nullptr, SW_SHOWNORMAL);
        };
        items.push_back(folder);

        MenuEntry autostart;
        autostart.label = app::i18n::t(L"开机自动启动");
        autostart.glyph = L"\uE7E8";
        autostart.checked = startup::is_enabled();
        autostart.on_activate = [st] {
            auto [ok, msg] = startup::toggle();
            printf("[main] 开机自启 %s：", ok ? "ok" : "FAILED");
            wprintf(L"%ls\n", msg.c_str());
            fflush(stdout);
            auto hwnd = hwnd_of(st->window);
            wchar_t text[1024]{};
            swprintf_s(text, L"%ls\n\n当前状态：%ls",
                       msg.c_str(), startup::describe().c_str());
            ::MessageBoxW(hwnd, text, L"开机自动启动",
                          MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONWARNING));
        };
        items.push_back(autostart);

        MenuEntry service;
        service.label = app::i18n::t(L"启动录制服务");
        service.glyph = L"\uE768";
        service.on_activate = [st] {
            auto hwnd = hwnd_of(st->window);
            if (ipc::service_alive())
            {
                ::MessageBoxW(hwnd, L"录制服务已经在跑了。", L"启动录制服务",
                              MB_OK | MB_ICONINFORMATION);
                return;
            }
            std::wstring err;
            bool ok = spawn_recorder_service(&err);
            if (ok)
            {
                ::Sleep(1200);
                ok = ipc::service_alive();
            }
            if (ok)
            {
                ::MessageBoxW(hwnd, L"录制服务已启动，可以用「新建」开始录屏。",
                              L"启动录制服务", MB_OK | MB_ICONINFORMATION);
            }
            else
            {
                wchar_t text[1024]{};
                swprintf_s(text, L"启动失败：%ls", err.c_str());
                ::MessageBoxW(hwnd, text, L"启动录制服务", MB_OK | MB_ICONWARNING);
            }
        };
        items.push_back(service);

        MenuEntry sep;
        sep.separator = true;
        items.push_back(sep);

        MenuEntry about;
        about.label = app::i18n::t(L"关于");
        about.glyph = L"\uE946";
        about.on_activate = [st] {
            auto hwnd = hwnd_of(st->window);
            ::MessageBoxW(hwnd,
                          L"WinSnipRec（C++/WinUI 3 原型）\n\n"
                          L"界面按 Python 版主界面的布局重建。\n"
                          L"设置复用同一份 settings.json。",
                          L"关于", MB_OK | MB_ICONINFORMATION);
        };
        items.push_back(about);

        MenuEntry quit;
        quit.label = app::i18n::t(L"退出");
        quit.glyph = L"\uE7E8";
        quit.on_activate = [st] {
            if (auto aw = st->window.AppWindow()) { aw.Destroy(); }
        };
        items.push_back(quit);

        popup_menu(st->more_button, /*right_align=*/true, std::move(items));
    };

    auto cmd = MakeCommandBar(
        st->mode == L"video" ? 1 : 0,
        icons::shape(st->shape, 18, c.text_primary),
        icons::mic(/*muted=*/!settings().mic_enabled, 18, c.text_primary),
        c.text_primary, c.text_secondary, c.accent, c.control_bg_hover,
        on_new, mode_changed, on_shape, on_audio, on_more);
    st->segmented = cmd.segmented;
    st->shape_button = cmd.shape_button;
    st->audio_button = cmd.audio_button;
    st->more_button = cmd.more_button;
    ui::ctl::Grid::SetRow(cmd.root, 1);
    root.Children().Append(cmd.root);

    // ---- 提示区 ----
    auto content = ui::ctl::Grid();
    content.Padding({ 24, 0, 24, 20 });
    // 必须给非 null 背景，否则 Grid 不参与命中测试，PointerMoved 收不到，
    // 悬停光效就永远不显示（Border 那套同理，见 nav.h 的注释）
    content.Background(ui::Brush(winrt::Windows::UI::Colors::Transparent()));

    auto& cfg1 = settings();
    st->hint = HotkeyHint::Make(
        main_hint_text(st->mode == L"video"), L"",
        c.text_primary, c.text_secondary, c.accent, cfg1.animations);

    content.Children().Append(st->hint.root());
    ui::ctl::Grid::SetRow(content, 2);
    root.Children().Append(content);

    // ---- 菜单浮层（比内容高一层，比光效低一层）----
    {
        auto layer = ui::ctl::Grid();
        layer.Background(ui::Brush(winrt::Windows::UI::Colors::Transparent()));
        layer.Visibility(ui::xaml::Visibility::Collapsed);
        ui::ctl::Grid::SetRowSpan(layer, 3);
        root.Children().Append(layer);
        st->menu_layer = layer;
    }

    // ---- 悬停光效 ----
    //
    // 用 Composition 的 SpriteVisual（见 reveal_overlay.h 顶部说明：XAML 的
    // RadialGradientBrush 改 Center 不重绘，光心会停在初始位置）。
    //
    // SetElementChildVisual 挂的视觉在**元素自身内容之下**，所以宿主必须是一个
    // **没有子元素的空元素** —— 否则光会被内容盖住看不见。
    // 这里放一个透明的空 Grid 在最上层当宿主。
    {
        auto host = ui::ctl::Grid();
        host.Background(ui::Brush(winrt::Windows::UI::Colors::Transparent()));
        host.IsHitTestVisible(false);      // 纯装饰，不挡事件
        ui::ctl::Grid::SetRowSpan(host, 3);
        root.Children().Append(host);

        auto reveal = RevealOverlay::Make(host, /*dark=*/appearance::is_dark());
        if (reveal.enabled())
        {
            auto rv = std::make_shared<RevealOverlay>(reveal);

            // 参照系必须统一。之前用 sender 当参照，结果：
            //   content 的原点是 (0,100)（它在第 3 行），标题栏是 (0,0)，
            //   命令栏是 (0,44) —— 而光效宿主是 (0,0)。
            //   鼠标在内容区时 y 偏上 100px，看起来就是"跟不上鼠标"。
            //
            // 现在固定用 root 做参照（它跨 3 行，原点就是窗口左上角），
            // 并且用 AddHandler(..., handledEventsToo=true) 保证子元素先处理
            // 并标记 handled 之后，root 这边仍然能收到。
            auto root_el = root;
            auto on_move2 = [rv, root_el](winrt::Windows::Foundation::IInspectable const&,
                                          ui::xaml::Input::PointerRoutedEventArgs const& e)
            {
                auto pos = e.GetCurrentPoint(root_el).Position();
                rv->move_to(pos.X, pos.Y, 620.0, 287.0, 1.0);
            };
            auto on_leave = [rv](winrt::Windows::Foundation::IInspectable const&,
                                 ui::xaml::Input::PointerRoutedEventArgs const&)
            {
                rv->hide();
            };

            auto moved_event = ui::xaml::UIElement::PointerMovedEvent();
            auto exited_event = ui::xaml::UIElement::PointerExitedEvent();
            // AddHandler 第二参数是 IInspectable，委托要装箱
            root.AddHandler(moved_event,
                            winrt::box_value(
                                ui::xaml::Input::PointerEventHandler(on_move2)),
                            true);
            root.AddHandler(exited_event,
                            winrt::box_value(
                                ui::xaml::Input::PointerEventHandler(on_leave)),
                            true);

            wprintf(L"[shell] reveal overlay: on (strength=%ls)\n",
                    settings().reveal_strength.c_str());
            printf("[shell] reveal noise: %s\n",
                   reveal.noise_enabled() ? "on" : "off");
        }
        else
        {
            printf("[shell] reveal overlay: off\n");
        }
        fflush(stdout);
    }

    // ============ 窗口 ============
    winrt::Microsoft::UI::Xaml::Window window;
    window.Title(winrt::hstring(app::i18n::t(L"截图工具")));
    // 关掉系统背景材质。SystemBackdrop(nullptr) 实测没生效（壁纸照样透），
    // 改用 DWM：DWMWA_SYSTEMBACKDROP_TYPE(38) = DWMSBT_NONE(1)。
    window.SystemBackdrop(nullptr);
    window.Content(root);

    if (auto aw = window.AppWindow())
    {
        // 620×287，照 CARD_WIDTH / CARD_HEIGHT
        aw.Resize({ 620, 287 });

        // DWM 层面关掉 Mica / Acrylic
        {
            HWND hwnd = hwnd_of(window);
            if (hwnd)
            {
                auto dwm = ::LoadLibraryW(L"dwmapi.dll");
                if (dwm)
                {
                    using PfnSet = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
                    auto fn = reinterpret_cast<PfnSet>(
                        ::GetProcAddress(dwm, "DwmSetWindowAttribute"));
                    if (fn)
                    {
                        constexpr DWORD kSystemBackdropType = 38;
                        constexpr int kNone = 1;   // DWMSBT_NONE
                        int none = kNone;
                        fn(hwnd, kSystemBackdropType, &none, sizeof(none));
                    }
                }
            }
        }

        // 内容延伸到标题栏，拖动交给系统托管。
        // 注意 ExtendsContentIntoTitleBar 在 AppWindow.TitleBar 上，
        // SetTitleBar（指定拖动区）在 Window 上。
        if (auto tb2 = aw.TitleBar())
        {
            tb2.ExtendsContentIntoTitleBar(true);
            // 系统 caption 按钮默认是浅色的（浅色底 + 深色图标），
            // 在深色窗口上会露出一块白底 —— 必须调色，否则右上角很突兀。
            tb2.ButtonBackgroundColor(winrt::Windows::UI::Colors::Transparent());
            tb2.ButtonForegroundColor(c.text_primary);
            tb2.ButtonHoverBackgroundColor(c.control_bg_hover);
            tb2.ButtonPressedBackgroundColor(c.control_bg_pressed);
            tb2.BackgroundColor(winrt::Windows::UI::Colors::Transparent());
        }
        window.SetTitleBar(tb.drag_area);

        // 托盘最小化：Window.Closed 不可取消，AppWindow.Closing 可以
        aw.Closing([](winrt::Microsoft::UI::Windowing::AppWindow const& sender,
                      winrt::Microsoft::UI::Windowing::AppWindowClosingEventArgs const& args)
        {
            if (g_rebuilding_main || !settings().minimize_to_tray)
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
    g_window = window;
    state::main_window = window;
    if (g_main_window_holder_changed) { g_main_window_holder_changed(window); }
    window.Activate();

    // 热键 / 托盘只注册一次；切换主题或语言会重建窗口，但不再重复注册。
    static bool system_started = false;
    if (system_started)
    {
        return;
    }
    system_started = true;

    // ============ 全局热键 ============
    static HotkeyManager hotkeys;
    if (hotkeys.start())
    {
        auto& cfg2 = settings();
        std::vector<HotkeyManager::Binding> binds = {
            { 1, { cfg2.hotkey_snip, L"Ctrl+Alt+S", L"Ctrl+Shift+S", L"Alt+F9" },
              [] { post_to_ui([] { auto r = actions::capture_once(); printf("[hotkey] %ls\n", r.message.c_str()); fflush(stdout); }); } },
            { 2, { cfg2.hotkey_record, L"Ctrl+Alt+R", L"Ctrl+Shift+R", L"Alt+F10" },
              [] { post_to_ui([] { auto r = actions::start_recording(); printf("[hotkey] %ls\n", r.message.c_str()); fflush(stdout); }); } },
            { 3, { cfg2.hotkey_pause, L"Ctrl+Alt+P", L"Alt+F11" },
              [] { post_to_ui([] { auto r = actions::toggle_pause(); printf("[hotkey] %ls\n", r.message.c_str()); fflush(stdout); }); } },
            { 4, { cfg2.hotkey_stop, L"Ctrl+Alt+Q", L"Alt+F12" },
              [] { post_to_ui([] { auto r = actions::stop_recording(); printf("[hotkey] %ls\n", r.message.c_str()); fflush(stdout); }); } },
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
        [] { post_to_ui([] { if (auto w = g_window) { w.Activate(); } }); },
        [] { post_to_ui([] { actions::capture_once(); }); },
        [] { post_to_ui([] { actions::start_recording(); }); },
        [] { post_to_ui([] { actions::toggle_pause(); }); },
        [] { post_to_ui([] { actions::stop_recording(); }); },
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

// 重建主窗口：主题 / 语言切换后调用。
// 热键和托盘已经由 system_started 保护，不会重复注册；
// 窗口对象通过 g_main_window_holder_changed 交回 App 持有。
inline void RebuildMainWindowForAppearance()
{
    auto old = g_window;
    g_rebuilding_main = true;
    g_window = nullptr;
    state::main_window = nullptr;
    if (old)
    {
        if (auto aw = old.AppWindow()) { aw.Destroy(); }
    }
    CreateMainWindowImpl();
    g_rebuilding_main = false;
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
