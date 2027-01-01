// onboarding.h —— 首次运行的引导向导
//
// 照 Python 版 winsnip/ui/onboarding.py（650 行）。核心思路：
// **窗口本身就是预览** —— 改界面风格 / 主题时，这个窗口立刻跟着变，
// 不需要缩略图，也不会和真实外观脱节。
//
//   720×470 卡片
//   左侧步骤栏（5 步），当前步高亮
//   右侧内容页：标题 + 描述 + 一个下拉
//   底部：上一步 / 下一步 / 跳过 / 完成
//
// 和 Python 版的差异：它有两个自绘控件（_StepItem / _ChoiceRow）带滑条动画，
// 这里用标准下拉代替 —— 功能一致，视觉上少一点动效。
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "config.h"
#include "dropdown.h"
#include "i18n.h"
#include "popup_menu.h"
#include "startup.h"
#include "title_bar.h"
#include "ui.h"
#include "window_style.h"

namespace app
{

// 一步的定义
struct OnboardingStep
{
    std::wstring rail_title;     // 左侧栏里显示的短标题
    std::wstring title;          // 右侧大标题
    std::wstring description;    // 右侧说明
    std::wstring key;            // 写回 settings 的字段名
    std::vector<std::wstring> values;    // 存进去的值
    std::vector<std::wstring> labels;    // 显示给用户看的标签
};

// 显示引导窗口。owner 为 null 时独立窗口。
// 关掉窗口后，改过的设置已经写盘。
inline void show_onboarding(winrt::Microsoft::UI::Xaml::Window const& owner = nullptr)
{
    auto c = appearance::colors();

    auto root = ui::ctl::Grid();
    root.RequestedTheme(appearance::element_theme());
    root.Background(ui::Brush(c.window_bg));

    // 行：标题栏 44 / 内容 * / 底栏 60
    ui::ctl::RowDefinition r0;
    r0.Height(ui::xaml::GridLength{ 44, ui::xaml::GridUnitType::Pixel });
    ui::ctl::RowDefinition r1;
    r1.Height(ui::xaml::GridLength{ 1, ui::xaml::GridUnitType::Star });
    ui::ctl::RowDefinition r2;
    r2.Height(ui::xaml::GridLength{ 60, ui::xaml::GridUnitType::Pixel });
    root.RowDefinitions().Append(r0);
    root.RowDefinitions().Append(r1);
    root.RowDefinitions().Append(r2);

    // 自绘下拉框的浮层容器：铺满窗口、最后加到 root，初始隐藏
    auto dropdown_layer = ui::ctl::Grid();
    dropdown_layer.Visibility(ui::xaml::Visibility::Collapsed);
    ui::DropdownHost dropdown_host{ root, dropdown_layer };

    winrt::Microsoft::UI::Xaml::Window w;
    w.Title(winrt::hstring(i18n::t(L"欢迎使用")));
    w.SystemBackdrop(nullptr);

    // ---- 步骤定义（照 Python 版 _build_steps）----
    size_t langCount = 0;
    auto const* langs = i18n::languages(langCount);
    std::vector<std::wstring> langValues;
    std::vector<std::wstring> langLabels;
    for (size_t i = 0; i < langCount; ++i)
    {
        langValues.push_back(langs[i].code);
        langLabels.push_back(langs[i].label);
    }

    std::vector<OnboardingStep> steps;
    steps.push_back(OnboardingStep{
        i18n::t(L"外观"), i18n::t(L"界面风格"),
        i18n::t(L"窗口圆角、材质与标题栏按钮的样式"),
        L"style",
        { L"win11", L"win10" },
        { L"Windows 11", L"Windows 10" } });
    steps.push_back(OnboardingStep{
        i18n::t(L"主题"), i18n::t(L"主题"),
        i18n::t(L"浅色或深色外观，默认跟随 Windows 设置"),
        L"theme",
        { L"system", L"light", L"dark" },
        { i18n::t(L"跟随系统"), i18n::t(L"浅色"), i18n::t(L"深色") } });
    steps.push_back(OnboardingStep{
        i18n::t(L"材质"), i18n::t(L"背景材质"),
        i18n::t(L"窗口背景的材质效果"),
        L"backdrop",
        { L"auto", L"classic", L"native" },
        { i18n::t(L"自动"), L"Windows 11", L"Windows 10" } });
    steps.push_back(OnboardingStep{
        i18n::t(L"光效"), i18n::t(L"光效强度"),
        i18n::t(L"跟随鼠标的高光强度，也用于按钮悬停边框"),
        L"reveal_strength",
        { L"weak", L"normal", L"strong" },
        { i18n::t(L"低"), i18n::t(L"中"), i18n::t(L"高") } });
    steps.push_back(OnboardingStep{
        i18n::t(L"语言"), i18n::t(L"界面语言"),
        i18n::t(L"切换后立即生效，无需重启"),
        L"language",
        langValues, langLabels });

    auto stepIndex = std::make_shared<int>(0);

    // ---- 标题栏 ----
    auto tb = MakeTitleBar(
        i18n::t(L"欢迎使用"), L"\uE946", c.text_primary,
        c.control_bg_hover, appearance::caption_close_hover(),
        [&w] { if (auto aw = w.AppWindow()) { ::ShowWindow(hwnd_of(w), SW_MINIMIZE); } },
        [] {},
        [&w] { if (auto aw = w.AppWindow()) { aw.Destroy(); } },
        /*show_buttons=*/false);
    ui::ctl::Grid::SetRow(tb.root, 0);
    root.Children().Append(tb.root);

    // ---- 内容区：左 rail + 右页面 ----
    auto body = ui::ctl::Grid();
    body.Padding({ 18, 18, 22, 18 });

    ui::ctl::ColumnDefinition col0;
    col0.Width(ui::xaml::GridLength{ 180, ui::xaml::GridUnitType::Pixel });
    ui::ctl::ColumnDefinition col1;
    col1.Width(ui::xaml::GridLength{ 1, ui::xaml::GridUnitType::Star });
    body.ColumnDefinitions().Append(col0);
    body.ColumnDefinitions().Append(col1);

    // 左栏
    auto rail = ui::ctl::StackPanel();
    rail.Spacing(4);
    auto railItems = std::make_shared<std::vector<ui::ctl::Border>>();
    for (size_t i = 0; i < steps.size(); ++i)
    {
        auto item = ui::ctl::Border();
        const double itemRadius = appearance::radius_control();
        item.CornerRadius({ itemRadius, itemRadius, itemRadius, itemRadius });
        item.Padding({ 10, 8, 10, 8 });
        item.Background(ui::Brush(winrt::Windows::UI::Colors::Transparent()));

        auto row = ui::ctl::StackPanel();
        row.Orientation(ui::ctl::Orientation::Horizontal);
        row.Spacing(8);

        auto num = ui::Text(std::to_wstring(i + 1), 12, 600);
        num.Foreground(ui::Brush(c.text_secondary));
        num.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
        row.Children().Append(num);

        auto label = ui::Text(steps[i].rail_title, 13, 400);
        label.Foreground(ui::Brush(c.text_primary));
        label.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
        row.Children().Append(label);

        item.Child(row);
        rail.Children().Append(item);
        railItems->push_back(item);
    }
    ui::ctl::Grid::SetColumn(rail, 0);
    body.Children().Append(rail);

    // 右页面
    auto page = ui::ctl::StackPanel();
    page.Spacing(12);
    page.Margin({ 16, 0, 0, 0 });

    auto pageTitle = ui::Title(L"");
    pageTitle.FontSize(24);
    page.Children().Append(pageTitle);

    auto pageDesc = ui::Body(L"");
    pageDesc.Foreground(ui::Brush(c.text_secondary));
    pageDesc.TextWrapping(ui::xaml::TextWrapping::Wrap);
    page.Children().Append(pageDesc);

    auto selectFn = std::make_shared<std::function<void(int)>>();
    auto pageCombo = ui::Dropdown::Make({}, 0,
        [selectFn](int i) { if (*selectFn) { (*selectFn)(i); } },
        dropdown_host, 240.0, ui::theme::control_height);
    pageCombo.trigger().HorizontalAlignment(ui::xaml::HorizontalAlignment::Left);
    pageCombo.trigger().Margin({ 0, 8, 0, 0 });
    page.Children().Append(pageCombo.trigger());

    // 当前步的说明文字（改完立刻反馈）
    auto stepNote = ui::Caption(L"");
    stepNote.Foreground(ui::Brush(c.accent));
    page.Children().Append(stepNote);

    ui::ctl::Grid::SetColumn(page, 1);
    body.Children().Append(page);

    ui::ctl::Grid::SetRow(body, 1);
    root.Children().Append(body);

    // ---- 底部按钮 ----
    auto footer = ui::ctl::Grid();
    footer.Padding({ 18, 0, 22, 0 });

    ui::ctl::ColumnDefinition f0;
    f0.Width(ui::xaml::GridLength{ 1, ui::xaml::GridUnitType::Star });
    ui::ctl::ColumnDefinition f1;
    f1.Width(ui::xaml::GridLength{ 0, ui::xaml::GridUnitType::Auto });
    footer.ColumnDefinitions().Append(f0);
    footer.ColumnDefinitions().Append(f1);

    auto skipBtn = ui::MakeButton(i18n::t(L"跳过"));
    skipBtn.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
    ui::ctl::Grid::SetColumn(skipBtn, 0);
    skipBtn.HorizontalAlignment(ui::xaml::HorizontalAlignment::Left);
    footer.Children().Append(skipBtn);

    auto btnRow = ui::ctl::StackPanel();
    btnRow.Orientation(ui::ctl::Orientation::Horizontal);
    btnRow.Spacing(8);
    btnRow.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
    btnRow.HorizontalAlignment(ui::xaml::HorizontalAlignment::Right);

    auto backBtn = ui::MakeButton(i18n::t(L"上一步"));
    auto nextBtn = ui::MakeButton(i18n::t(L"下一步"), true, c.accent);
    auto doneBtn = ui::MakeButton(i18n::t(L"完成"), true, c.accent);
    btnRow.Children().Append(backBtn);
    btnRow.Children().Append(nextBtn);
    btnRow.Children().Append(doneBtn);
    ui::ctl::Grid::SetColumn(btnRow, 1);
    footer.Children().Append(btnRow);

    ui::ctl::Grid::SetRow(footer, 2);
    root.Children().Append(footer);

    // 下拉浮层：盖在标题栏 / 内容 / 底栏之上
    ui::ctl::Grid::SetRowSpan(dropdown_layer, 3);
    root.Children().Append(dropdown_layer);

    // ---- 逻辑 ----
    struct UI
    {
        std::shared_ptr<int> index;
        std::vector<OnboardingStep> steps;
        std::shared_ptr<std::vector<ui::ctl::Border>> rail;
        ui::ctl::TextBlock title;
        ui::ctl::TextBlock desc;
        ui::Dropdown combo;
        ui::ctl::TextBlock note;
        ui::ctl::Border back;
        ui::ctl::Border next;
        ui::ctl::Border done;
        ui::ctl::Border skip;
        winrt::Windows::UI::Color accent;
        winrt::Windows::UI::Color fg2;
    };
    auto ui2 = std::make_shared<UI>();
    ui2->index = stepIndex;
    ui2->steps = steps;
    ui2->rail = railItems;
    ui2->title = pageTitle;
    ui2->desc = pageDesc;
    ui2->combo = pageCombo;
    ui2->note = stepNote;
    ui2->back = backBtn;
    ui2->next = nextBtn;
    ui2->done = doneBtn;
    ui2->skip = skipBtn;
    ui2->accent = c.accent;
    ui2->fg2 = c.text_secondary;

    // 把步骤渲染到界面
    auto render = [ui2, c]()
    {
        int i = *ui2->index;
        if (i < 0) { i = 0; }
        if (i >= static_cast<int>(ui2->steps.size())) { i = static_cast<int>(ui2->steps.size()) - 1; }
        auto& step = ui2->steps[i];

        // 左栏高亮
        for (size_t k = 0; k < ui2->rail->size(); ++k)
        {
            auto& item = (*ui2->rail)[k];
            if (static_cast<int>(k) == i)
            {
                item.Background(ui::Brush(c.control_bg_hover));
            }
            else
            {
                item.Background(ui::Brush(winrt::Windows::UI::Colors::Transparent()));
            }
        }

        ui2->title.Text(winrt::hstring(step.title));
        ui2->desc.Text(winrt::hstring(step.description));

        // 自绘下拉：重填选项并选中当前值（不会触发 on_change）
        auto& cfg = settings();
        std::wstring current;
        if (step.key == L"style") { current = cfg.style; }
        else if (step.key == L"theme") { current = cfg.theme; }
        else if (step.key == L"backdrop") { current = cfg.backdrop; }
        else if (step.key == L"reveal_strength") { current = cfg.reveal_strength; }
        else if (step.key == L"language") { current = cfg.language; }
        int sel = 0;
        for (size_t k = 0; k < step.values.size(); ++k)
        {
            if (step.values[k] == current)
            {
                sel = static_cast<int>(k);
                break;
            }
        }
        ui2->combo.set_items(step.labels, sel);

        // 按钮可见性：第一步没有「上一步」，最后一步只有「完成」
        bool first = (i == 0);
        bool last = (i == static_cast<int>(ui2->steps.size()) - 1);
        ui2->back.Visibility(first ? ui::xaml::Visibility::Collapsed
                                   : ui::xaml::Visibility::Visible);
        ui2->next.Visibility(last ? ui::xaml::Visibility::Collapsed
                                  : ui::xaml::Visibility::Visible);
        ui2->done.Visibility(last ? ui::xaml::Visibility::Visible
                                  : ui::xaml::Visibility::Collapsed);
        ui2->note.Text(L"");
    };

    // 下拉变更 -> 立刻写盘并反馈（回调只拿 weak_ptr，避免 UI -> Dropdown -> 回调 -> UI 成环）
    *selectFn = [weakUi = std::weak_ptr<UI>(ui2)](int sel)
    {
        auto ui2 = weakUi.lock();
        if (!ui2) { return; }
        int i = *ui2->index;
        if (i < 0 || i >= static_cast<int>(ui2->steps.size()))
        {
            return;
        }
        if (sel < 0 || sel >= static_cast<int>(ui2->steps[i].values.size()))
        {
            return;
        }
        auto& cfg = settings();
        auto const& value = ui2->steps[i].values[sel];
        if (ui2->steps[i].key == L"style") { cfg.style = value; }
        else if (ui2->steps[i].key == L"theme") { cfg.theme = value; }
        else if (ui2->steps[i].key == L"backdrop") { cfg.backdrop = value; }
        else if (ui2->steps[i].key == L"reveal_strength") { cfg.reveal_strength = value; }
        else if (ui2->steps[i].key == L"language") { cfg.language = value; }
        cfg.save();

        ui2->note.Text(winrt::hstring(i18n::t(L"已保存")));
        printf("[onboarding] %ls = %ls\n",
               ui2->steps[i].key.c_str(), value.c_str());
        fflush(stdout);
    };

    // 导航
    auto go = [render](int delta)
    {
        // 需要拿到 index，用 render 的闭包无法直接改，这里靠 ui2 里的 shared_ptr
        (void)delta;
        render();
    };
    (void)go;

    backBtn.Tapped([ui2, render](
        winrt::Windows::Foundation::IInspectable const&,
        ui::xaml::Input::TappedRoutedEventArgs const&)
    {
        if (*ui2->index > 0)
        {
            --(*ui2->index);
            render();
        }
    });
    nextBtn.Tapped([ui2, render](
        winrt::Windows::Foundation::IInspectable const&,
        ui::xaml::Input::TappedRoutedEventArgs const&)
    {
        if (*ui2->index + 1 < static_cast<int>(ui2->steps.size()))
        {
            ++(*ui2->index);
            render();
        }
    });
    doneBtn.Tapped([&w](
        winrt::Windows::Foundation::IInspectable const&,
        ui::xaml::Input::TappedRoutedEventArgs const&)
    {
        if (auto aw = w.AppWindow()) { aw.Destroy(); }
    });
    skipBtn.Tapped([&w](
        winrt::Windows::Foundation::IInspectable const&,
        ui::xaml::Input::TappedRoutedEventArgs const&)
    {
        if (auto aw = w.AppWindow()) { aw.Destroy(); }
    });

    render();

    // ---- 窗口 ----
    w.Content(root);
    if (auto aw = w.AppWindow())
    {
        aw.Resize({ 720, 470 });

        HWND hwnd = hwnd_of(w);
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
                    constexpr DWORD kBackdrop = 38;
                    constexpr int kNone = 1;
                    int none = kNone;
                    fn(hwnd, kBackdrop, &none, sizeof(none));
                }
            }
        }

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


    static std::vector<winrt::Microsoft::UI::Xaml::Window> keep;
    keep.push_back(w);
}

}  // namespace app
