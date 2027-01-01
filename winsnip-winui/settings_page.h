// settings_page.h —— 设置页：控件全部接上 config.h 的读写
//
// 结构和 Python 版的 winsnip/ui/settings_dialog.py 一一对应：
// 外观 / 更新 / 录制 / 音频 / 保存位置 / 快捷键
//
// 和 Python 版共用 %APPDATA%\WinSnipRec\settings.json，
// 字段名、默认值、取值域都照 settings.py 抄。
//
// 每次改动立即写盘（Python 版也是这个行为），没有"应用/确定"按钮。
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "config.h"
#include "dropdown.h"
#include "input_box.h"
#include "ui_state.h"
#include "startup.h"
#include "toast.h"
#include "easter_egg.h"
#include "update.h"
#include "ui.h"

namespace app
{

namespace detail
{

// 组合框下标 <-> 配置里的字符串值。两边必须一一对应。
struct ChoiceMap
{
    std::vector<std::wstring> values;   // 下标 -> 配置值
    std::vector<std::wstring> labels;   // 下标 -> 界面文字
};

inline int index_of(ChoiceMap const& m, std::wstring const& value)
{
    for (size_t i = 0; i < m.values.size(); ++i)
    {
        if (m.values[i] == value)
        {
            return static_cast<int>(i);
        }
    }
    return 0;
}

// 一个"下拉框 + 立即写配置"的组合
inline ui::Dropdown BindCombo(ChoiceMap const& m, std::wstring& target,
                              ui::DropdownHost host,
                              std::function<void()> after = nullptr)
{
    std::vector<std::wstring> labels;
    labels.reserve(m.labels.size());
    for (auto const& l : m.labels)
    {
        labels.push_back(app::i18n::t(l));
    }
    int initial = index_of(m, target);
    auto values = std::make_shared<std::vector<std::wstring>>(m.values);
    auto* target_ptr = &target;
    return ui::Dropdown::Make(
        std::move(labels), initial,
        [values, target_ptr, after](int i)
        {
            if (i >= 0 && i < static_cast<int>(values->size()))
            {
                *target_ptr = (*values)[i];
                settings().save();
                if (save_error() != 0)
                {
                    show_toast(L"配置保存失败", L"没有写 settings.json 的权限", L"\uE783");
                }
                if (after) { after(); }
            }
        },
        host, 160.0, ui::theme::control_height);
}

inline ui::ctl::ToggleSwitch BindToggle(bool& target, std::function<void()> after = nullptr)
{
    bool* target_ptr = &target;
    return ui::MakeToggle(target, [target_ptr, after](bool v)
    {
        *target_ptr = v;
        settings().save();
        if (save_error() != 0)
        {
            show_toast(L"配置保存失败", L"没有写 settings.json 的权限", L"\uE783");
        }
        if (after) { after(); }
    });
}

// 整数下拉（帧率 / 画质 / 倒计时）
inline ui::Dropdown BindIntCombo(std::vector<int> const& values,
                                 std::vector<std::wstring> const& labels,
                                 int& target,
                                 ui::DropdownHost host,
                                 std::function<void()> after = nullptr)
{
    std::vector<std::wstring> display;
    display.reserve(labels.size());
    for (auto const& l : labels)
    {
        display.push_back(app::i18n::t(l));
    }
    int initial = 0;
    for (size_t i = 0; i < values.size(); ++i)
    {
        if (values[i] == target) { initial = static_cast<int>(i); break; }
    }
    auto vals = std::make_shared<std::vector<int>>(values);
    auto* target_ptr = &target;
    return ui::Dropdown::Make(
        std::move(display), initial,
        [vals, target_ptr, after](int i)
        {
            if (i >= 0 && i < static_cast<int>(vals->size()))
            {
                *target_ptr = (*vals)[i];
                settings().save();
                if (after) { after(); }
            }
        },
        host, 160.0, ui::theme::control_height);
}

}  // namespace detail

inline ui::ctl::Page MakeSettingsPage(std::function<void()> on_refresh = nullptr,
                                      ui::DropdownHost dropdown_host = {})
{
    auto& cfg = settings();
    auto c = appearance::colors();
    auto fg1 = ui::Brush(c.text_primary);
    auto fg2 = ui::Brush(c.text_secondary);
    auto divider = ui::Brush(c.separator);
    auto cardBg = ui::Brush(c.card_bg);
    auto cardBorder = ui::Brush(c.separator);

    auto root = ui::ctl::StackPanel();
    // 让 ComboBox / ToggleSwitch / ScrollViewer 等系统模板控件跟随当前主题
    root.RequestedTheme(appearance::element_theme());
    root.Padding({ ui::theme::space_24, ui::theme::space_24,
                   ui::theme::space_24, ui::theme::space_32 });
    root.Spacing(ui::theme::space_4);

    // 所有设置行都记下来，供搜索过滤用
    struct FilterRow
    {
        ui::ctl::Grid root{ nullptr };
        std::wstring haystack;   // 标题 + 副标题，小写，用于匹配
    };
    auto rows = std::make_shared<std::vector<FilterRow>>();

    auto addRow = [rows, fg1, fg2, divider](ui::ctl::StackPanel& box,
                                             std::wstring_view title,
                                             std::wstring_view subtitle,
                                             ui::xaml::UIElement const& control)
    {
        auto row = ui::MakeSettingRow(title, subtitle, control, fg1, fg2, divider);
        box.Children().Append(row.root);
        std::wstring hay{ title };
        hay += L" ";
        hay += subtitle;
        hay += L" ";
        hay += app::i18n::t(std::wstring(title));
        hay += L" ";
        hay += app::i18n::t(std::wstring(subtitle));
        for (auto& ch : hay) { ch = static_cast<wchar_t>(towlower(ch)); }
        rows->push_back(FilterRow{ row.root, hay });
    };

    auto heading = ui::Title(L"设置");
    heading.Foreground(fg1);
    heading.Margin({ 0, 0, 0, ui::theme::space_16 });
    root.Children().Append(heading);

    // ---- 搜索框 ----
    // 照 Python 版顶部的「搜索设置」。真正的输入框是原生 EDIT（ctl::TextBox 会崩），
    // 所以这里是一个假的框：点一下弹 input_box，输入后过滤下面的设置行。
    {
        auto searchText = ui::Caption(L"搜索设置");
        searchText.Foreground(fg2);
        searchText.Margin({ 12, 0, 0, 0 });
        searchText.VerticalAlignment(ui::xaml::VerticalAlignment::Center);

        auto searchIcon = ui::ctl::FontIcon();
        searchIcon.Glyph(L"\uE721");   // Search
        searchIcon.FontFamily(ui::media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
        searchIcon.FontSize(14);
        searchIcon.Foreground(fg2);
        searchIcon.Margin({ 12, 0, 0, 0 });
        searchIcon.VerticalAlignment(ui::xaml::VerticalAlignment::Center);

        auto searchGrid = ui::ctl::Grid();
        ui::xaml::GridLength autoL2{ 0, ui::xaml::GridUnitType::Auto };
        ui::xaml::GridLength starL2{ 1, ui::xaml::GridUnitType::Star };
        ui::ctl::ColumnDefinition sc0; sc0.Width(autoL2);
        ui::ctl::ColumnDefinition sc1; sc1.Width(starL2);
        searchGrid.ColumnDefinitions().Append(sc0);
        searchGrid.ColumnDefinitions().Append(sc1);
        ui::ctl::Grid::SetColumn(searchIcon, 0);
        searchGrid.Children().Append(searchIcon);
        ui::ctl::Grid::SetColumn(searchText, 1);
        searchGrid.Children().Append(searchText);

        auto searchBox = ui::ctl::Border();
        searchBox.Height(32);
        const double searchRadius = app::appearance::radius_control();
        searchBox.CornerRadius({ searchRadius, searchRadius, searchRadius, searchRadius });
        searchBox.Background(ui::Brush(c.control_bg));
        searchBox.BorderBrush(ui::Brush(c.control_border));
        searchBox.BorderThickness({ 1, 1, 1, 1 });
        searchBox.Child(searchGrid);
        searchBox.Margin({ 0, 0, 0, ui::theme::space_8 });

        // 点一下弹输入框，输入后过滤
        searchBox.Tapped([rows, searchText, fg2](
            winrt::Windows::Foundation::IInspectable const&,
            ui::xaml::Input::TappedRoutedEventArgs const&)
        {
            std::wstring query = L"";
            if (!input_box(L"搜索设置", L"留空显示全部；输入关键字过滤下面的设置项", query))
            {
                return;
            }

            // 彩蛋入口（照 Python 版：在设置页输入触发词「廉丰榕」）
            if (detail::triggers(query))
            {
                printf("[egg] 搜索框里输入了触发词，弹彩蛋\n");
                fflush(stdout);
                show_easter_egg();
                return;
            }
            std::wstring q;
            for (auto ch : query) { q += static_cast<wchar_t>(towlower(ch)); }

            for (auto& r : *rows)
            {
                bool show = q.empty() || r.haystack.find(q) != std::wstring::npos;
                r.root.Visibility(show ? ui::xaml::Visibility::Visible
                                       : ui::xaml::Visibility::Collapsed);
            }
            searchText.Text(q.empty() ? app::i18n::t(L"搜索设置") : query);
            searchText.Foreground(fg2);
        });

        root.Children().Append(searchBox);
    }

    // 写盘后的提示（右下角一行小字，改完立刻能看到生效）
    auto hint = ui::Caption(L"改动会立即保存到 settings.json");
    hint.Foreground(fg2);
    hint.Margin({ 0, 0, 0, ui::theme::space_8 });
    root.Children().Append(hint);

    using detail::BindToggle;
    using detail::ChoiceMap;
    auto bindCombo = [dropdown_host](ChoiceMap const& m, std::wstring& target,
                                     std::function<void()> after = nullptr)
    {
        return detail::BindCombo(m, target, dropdown_host, std::move(after));
    };
    auto bindIntCombo = [dropdown_host](std::vector<int> const& values,
                                        std::vector<std::wstring> const& labels,
                                        int& target,
                                        std::function<void()> after = nullptr)
    {
        return detail::BindIntCombo(values, labels, target, dropdown_host, std::move(after));
    };

    // ---------------- 外观 ----------------
    root.Children().Append(ui::SectionHeader(L"外观", fg1));
    {
        auto box = ui::ctl::StackPanel();

        ChoiceMap lang{ { L"system", L"zh-Hans", L"zh-Hant", L"en", L"ja" },
                        { L"跟随系统", L"简体中文", L"繁體中文", L"English", L"日本語" } };
        // 语言切换：写盘 + 立即切换 i18n + 重建界面（设置窗口当场变成新语言）
        addRow(box, L"界面语言", L"切换后立即生效，无需重启",
               bindCombo(lang, cfg.language, [on_refresh]
               {
                   app::i18n::set_language(settings().language);
                   if (on_refresh) { on_refresh(); }
               }));

        ChoiceMap theme{ { L"system", L"light", L"dark" },
                         { L"跟随系统", L"浅色", L"深色" } };
        // 主题切换：写盘后立刻重画界面
        addRow(box, L"主题", L"浅色或深色外观，默认跟随 Windows 设置",
               bindCombo(theme, cfg.theme, [on_refresh]
               {
                   if (on_refresh) { on_refresh(); }
               }));

        // 顺序照 Python 版：跟随系统 / Windows 11 / Windows 10
        ChoiceMap style{ { L"system", L"win11", L"win10" },
                         { L"跟随系统", L"Windows 11", L"Windows 10" } };
        addRow(box, L"界面风格", L"窗口圆角、材质与标题栏按钮的样式",
                   bindCombo(style, cfg.style));

        ChoiceMap backdrop{ { L"auto", L"native", L"classic" },
                            { L"自动", L"Mica", L"Acrylic", L"纯色" } };
        addRow(box, L"背景材质", L"本机实测不支持系统实时模糊（已自动回退到壁纸材质）",
                   bindCombo(backdrop, cfg.backdrop));

        addRow(box, L"最小化到系统托盘", L"关闭窗口时继续在后台运行，可随时用快捷键唤起",
                   BindToggle(cfg.minimize_to_tray));

        addRow(box, L"录制完成后打开文件夹", L"结束时自动在资源管理器中定位文件",
                   BindToggle(cfg.open_folder_when_done));

        // 开机自动启动：开关状态来自注册表，说明文字用 startup::describe()
        {
            auto autostartBtn = ui::MakeButton(
                startup::is_enabled() ? L"已开启" : L"已关闭");
            autostartBtn.Tapped([autostartBtn](
                winrt::Windows::Foundation::IInspectable const&,
                ui::xaml::Input::TappedRoutedEventArgs const&)
            {
                auto [ok, msg] = startup::toggle();
                printf("[settings] 开机自启 %s：", ok ? "ok" : "FAILED");
                wprintf(L"%ls\n", msg.c_str());
                fflush(stdout);
                if (auto border = autostartBtn)
                {
                    if (auto child = border.Child())
                    {
                        if (auto tb = child.try_as<ui::ctl::TextBlock>())
                        {
                            tb.Text(startup::is_enabled() ? L"已开启" : L"已关闭");
                        }
                    }
                }
            });
            addRow(box, L"开机自动启动", startup::describe(),
                       autostartBtn);
        }

        addRow(box, L"界面动画", L"启动动画、窗口淡入与滑动效果",
                   BindToggle(cfg.animations));

        ChoiceMap minanim{ { L"auto", L"native", L"drawn" },
                           { L"跟随系统", L"强制原生", L"自绘（带动画）" } };
        addRow(box, L"最小化动画", L"系统报告可播就用原生；原生播不出来时改「自绘」",
                   bindCombo(minanim, cfg.minimize_animation));

        // 光效强度：低/中/高（照 Python 版的 REVEAL_LEVELS / REVEAL_VALUES）
        ChoiceMap reveal{ { L"weak", L"normal", L"strong" }, { L"低", L"中", L"高" } };
        addRow(box, L"光效强度", L"跟随鼠标的高光强度，也用于按钮悬停边框",
                   bindCombo(reveal, cfg.reveal_strength));

        // 背景不透明度：Python 版是滑块（0..100），这里用「点开输入框」
        // —— ctl::Slider 的模板依赖 XamlControlsResources（见 docs/winui3-gotchas.md）
        auto opacityBtn = ui::MakeButton(std::to_wstring(cfg.backdrop_opacity));
        opacityBtn.Tapped([opacityBtn](
            winrt::Windows::Foundation::IInspectable const&,
            ui::xaml::Input::TappedRoutedEventArgs const&)
        {
            std::wstring value = std::to_wstring(settings().backdrop_opacity);
            if (!input_box(L"背景不透明度", L"0 = 几乎全透，100 = 接近实心", value))
            {
                return;
            }
            int v = _wtoi(value.c_str());
            if (v < 0) { v = 0; }
            if (v > 100) { v = 100; }
            settings().backdrop_opacity = v;
            settings().save();
            if (auto border = opacityBtn)
            {
                if (auto child = border.Child())
                {
                    if (auto tb = child.try_as<ui::ctl::TextBlock>())
                    {
                        tb.Text(std::to_wstring(v));
                    }
                }
            }
        });
        addRow(box, L"背景不透明度", L"窗口背景的实心程度：越小越透，越能看清桌面内容",
                   opacityBtn);

        root.Children().Append(ui::Card(box, cardBg, cardBorder));
    }

    // ---------------- 更新 ----------------
    root.Children().Append(ui::SectionHeader(L"更新", fg1));
    {
        auto box = ui::ctl::StackPanel();

        ChoiceMap chan{ { L"stable", L"preview" }, { L"稳定版", L"预览版" } };
        addRow(box, L"更新通道", L"稳定版只收正式发布；预览版会提前收到测试版本",
                   bindCombo(chan, cfg.update_channel));

        // 镜像 / 代理是文本项，点一下在「有值 / 清空」之间切换。
        // 完整的文本编辑框以后再做（TextBox 需要 XamlControlsResources，见文档）。
        // 文本项：点按钮弹原生输入框（ctl::TextBox 在 unpackaged 下会崩）
        auto mirrorBtn = ui::MakeButton(cfg.update_mirror.empty() ? L"（直连）"
                                                                  : cfg.update_mirror);
        mirrorBtn.Tapped([mirrorBtn, fg1](
            winrt::Windows::Foundation::IInspectable const&,
            winrt::Microsoft::UI::Xaml::Input::TappedRoutedEventArgs const&)
        {
            std::wstring value = settings().update_mirror;
            if (!input_box(L"下载镜像", L"GitHub 下载加速前缀，留空则直连", value))
            {
                return;
            }
            settings().update_mirror = value;
            settings().save();
            // 更新按钮上的文字
            if (auto border = mirrorBtn)
            {
                if (auto child = border.Child())
                {
                    if (auto tb = child.try_as<ui::ctl::TextBlock>())
                    {
                        tb.Text(value.empty() ? L"（直连）" : value);
                    }
                }
            }
        });
        addRow(box, L"下载镜像", L"GitHub 下载加速前缀，留空则直连", mirrorBtn);

        auto proxyBtn = ui::MakeButton(cfg.update_proxy.empty() ? L"（跟随系统）"
                                                                 : cfg.update_proxy);
        proxyBtn.Tapped([proxyBtn](
            winrt::Windows::Foundation::IInspectable const&,
            winrt::Microsoft::UI::Xaml::Input::TappedRoutedEventArgs const&)
        {
            std::wstring value = settings().update_proxy;
            if (!input_box(L"网络代理",
                           L"留空跟随系统代理；direct 强制直连；也可填 http://127.0.0.1:7890",
                           value))
            {
                return;
            }
            settings().update_proxy = value;
            settings().save();
            if (auto border = proxyBtn)
            {
                if (auto child = border.Child())
                {
                    if (auto tb = child.try_as<ui::ctl::TextBlock>())
                    {
                        tb.Text(value.empty() ? L"（跟随系统）" : value);
                    }
                }
            }
        });
        addRow(box, L"网络代理", L"留空跟随 Windows 系统代理；direct 强制直连", proxyBtn);

        // 「立即检查」：同步调 update::check()。网络请求最多 8 秒
        // （WinHTTP 超时），期间界面会短暂卡一下 —— 和 Python 版一样是同步的。
        {
            auto updateNote = ui::Caption(L"尚未检查");
            updateNote.Foreground(fg2);
            updateNote.Margin({ 0, 4, 0, 0 });

            auto checkBtn = ui::MakeButton(L"立即检查", true);
            checkBtn.Tapped([checkBtn, updateNote](
                winrt::Windows::Foundation::IInspectable const&,
                ui::xaml::Input::TappedRoutedEventArgs const&)
            {
                updateNote.Text(L"检查中…");
                printf("[update] 开始检查\n");
                fflush(stdout);

                auto info = update::check(L"", settings().update_channel);
                if (!info.error.empty())
                {
                    updateNote.Text(L"检查失败：" + info.error);
                    wprintf(L"[update] 失败：%ls\n", info.error.c_str());
                    fflush(stdout);
                    return;
                }
                if (info.found)
                {
                    updateNote.Text(L"发现新版本 " + info.version);
                    wprintf(L"[update] 有新版本 %ls -> %ls\n",
                            info.version.c_str(), info.url.c_str());
                    fflush(stdout);
                    std::wstring prompt = L"发现新版本 " + info.version
                                        + L"\n\n当前版本：" + std::wstring(update::kCurrentVersion)
                                        + L"\n\n要打开下载页吗？";
                    if (::MessageBoxW(nullptr, prompt.c_str(), L"检查更新",
                                      MB_YESNO | MB_ICONINFORMATION) == IDYES)
                    {
                        auto target = update::mirror_url(info.url, settings().update_mirror);
                        ::ShellExecuteW(nullptr, L"open", target.c_str(),
                                        nullptr, nullptr, SW_SHOWNORMAL);
                    }
                }
                else
                {
                    updateNote.Text(L"已是最新版本（"
                                    + std::wstring(update::kCurrentVersion) + L"）");
                    printf("[update] 已是最新\n");
                    fflush(stdout);
                }
            });

            addRow(box, L"检查更新", L"从 GitHub Releases 查是否有新版本", checkBtn);
            box.Children().Append(updateNote);
        }

        root.Children().Append(ui::Card(box, cardBg, cardBorder));
    }

    // ---------------- 录制 ----------------
    root.Children().Append(ui::SectionHeader(L"录制", fg1));
    {
        auto box = ui::ctl::StackPanel();

        addRow(box, L"帧率", L"60 fps 更顺滑，30 fps 体积更小",
               bindIntCombo({ 15, 24, 30, 60 },
                            { L"15 fps", L"24 fps", L"30 fps", L"60 fps" },
                            cfg.fps));

        addRow(box, L"画质", L"CRF 越低越清晰，文件越大",
               bindIntCombo({ 18, 23, 28 },
                            { L"高（CRF 18）", L"中（CRF 23）", L"低（CRF 28）" },
                            cfg.crf));

        addRow(box, L"录制鼠标光标", L"录屏时把鼠标指针画进画面",
                   BindToggle(cfg.capture_cursor));

        addRow(box, L"开始前倒计时", L"选好区域后先倒数几秒再开始录",
                   bindIntCombo({ 0, 3, 5, 10 }, { L"不倒数", L"3 秒", L"5 秒", L"10 秒" }, cfg.countdown));

        addRow(box, L"录制系统声音", L"需要系统里有可用的立体声混音设备",
                   BindToggle(cfg.system_audio));

        root.Children().Append(ui::Card(box, cardBg, cardBorder));
    }

    // ---------------- 音频 ----------------
    root.Children().Append(ui::SectionHeader(L"音频", fg1));
    {
        auto box = ui::ctl::StackPanel();

        addRow(box, L"麦克风", L"录屏时同时录入麦克风",
                   BindToggle(cfg.mic_enabled));

        addRow(box, L"麦克风设备", L"留空使用系统默认设备",
                   ui::Dropdown::Make({ app::i18n::t(L"系统默认"), app::i18n::t(L"（未检测到设备）") }, 0, nullptr, dropdown_host, 160.0, ui::theme::control_height));

        root.Children().Append(ui::Card(box, cardBg, cardBorder));
    }

    // ---------------- 保存位置 ----------------
    root.Children().Append(ui::SectionHeader(L"保存位置", fg1));
    {
        auto box = ui::ctl::StackPanel();

        auto videoCaption = ui::Caption(cfg.video_dir);
        videoCaption.Foreground(fg2);
        addRow(box, L"视频目录", cfg.video_dir,
                   ui::MakeButton(L"打开"));

        addRow(box, L"图片目录", cfg.image_dir,
                   ui::MakeButton(L"打开"));

        root.Children().Append(ui::Card(box, cardBg, cardBorder));
    }

    // ---------------- 快捷键 ----------------
    root.Children().Append(ui::SectionHeader(L"快捷键", fg1));
    {
        auto box = ui::ctl::StackPanel();

        // 一个可编辑的热键项：点按钮弹输入框，改完立即存盘
        auto hotkeyRow = [&](std::wstring const& title, std::wstring const& subtitle,
                             std::wstring& target)
        {
            auto btn = ui::MakeButton(target);
            std::wstring* tgt = &target;
            btn.Tapped([btn, tgt](
                winrt::Windows::Foundation::IInspectable const&,
                winrt::Microsoft::UI::Xaml::Input::TappedRoutedEventArgs const&)
            {
                std::wstring value = *tgt;
                if (!input_box(L"设置快捷键",
                               L"格式：Ctrl+Alt+S（修饰键 Ctrl/Alt/Shift/Win，主键 A-Z/0-9/F1-F24）",
                               value))
                {
                    return;
                }
                if (value.empty())
                {
                    return;
                }
                *tgt = value;
                settings().save();
                if (auto border = btn)
                {
                    if (auto child = border.Child())
                    {
                        if (auto tb = child.try_as<ui::ctl::TextBlock>())
                        {
                            tb.Text(value);
                        }
                    }
                }
            });
            addRow(box, title, subtitle, btn);
        };

        hotkeyRow(L"截图", L"任意界面按下即开始框选", cfg.hotkey_snip);
        hotkeyRow(L"录屏", L"任意界面按下即开始框选", cfg.hotkey_record);
        hotkeyRow(L"暂停 / 继续", L"录制过程中生效", cfg.hotkey_pause);
        hotkeyRow(L"停止", L"录制过程中生效", cfg.hotkey_stop);
        // 真实注册结果：多少条成功、哪些被占用
        auto hotkeyHint = ui::Caption(L"");
        hotkeyHint.Margin({ 0, ui::theme::space_8, 0, 0 });
        if (state::hotkey_total > 0)
        {
            if (state::hotkey_ok == state::hotkey_total)
            {
                hotkeyHint.Text(L"4 条热键全部生效 ✓　改键位后需重启程序重新注册");
                hotkeyHint.Foreground(fg2);
            }
            else
            {
                std::wstring detail;
                for (auto const& f : state::hotkey_failed)
                {
                    if (!detail.empty()) { detail += L"、"; }
                    detail += f;
                }
                wchar_t buf[512]{};
                swprintf_s(buf,
                           L"只注册上 %d/%d —— %ls 被其它程序占用，点上面的按钮换个组合再重启",
                           state::hotkey_ok, state::hotkey_total, detail.c_str());
                hotkeyHint.Text(buf);
                // 失败时用告警色（accent 的对比色不好找，用橙）
                hotkeyHint.Foreground(ui::Brush(ui::theme::rgb(0xFF, 0xB9, 0x00)));
            }
        }
        else
        {
            hotkeyHint.Text(L"热键还没注册（改键位后需重启程序）");
            hotkeyHint.Foreground(fg2);
        }
        box.Children().Append(hotkeyHint);

        root.Children().Append(ui::Card(box, cardBg, cardBorder));
    }

    // ---------------- 配置文件位置 ----------------
    root.Children().Append(ui::SectionHeader(L"配置", fg1));
    {
        auto box = ui::ctl::StackPanel();
        addRow(box, L"配置文件", settings_path(),
                   ui::MakeButton(L"打开目录"));
        root.Children().Append(ui::Card(box, cardBg, cardBorder));
    }

    auto scroll = ui::ctl::ScrollViewer();
    scroll.Content(root);
    scroll.VerticalScrollBarVisibility(ui::ctl::ScrollBarVisibility::Auto);
    scroll.HorizontalScrollMode(ui::ctl::ScrollMode::Disabled);
    scroll.HorizontalScrollBarVisibility(ui::ctl::ScrollBarVisibility::Disabled);

    auto page = ui::ctl::Page();
    page.Background(ui::Brush(c.window_bg));
    page.Content(scroll);
    return page;
}

}  // namespace app
