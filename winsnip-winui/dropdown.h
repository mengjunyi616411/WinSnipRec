// dropdown.h —— 自绘下拉框（替换原生 ComboBox，带展开动画）
//
// 为什么不用 ctl::ComboBox：
//   · 它的弹层模板藏在 XamlControlsResources 里，拿不到也改不了展开过程；
//   · 这里要的是 Fluent 观感：圆角 6 面板、悬停高亮、选中项打勾，
//     打开时淡入 + 4px 轻微下滑（220ms，decelerate），和 Python 版实测观感一致。
//
// 实现方式和 FluentMenu 一样：窗口根 Grid 最上层放一个铺满窗口的浮层容器
// （由窗口创建，初始 Collapsed），展开时把遮罩 + 面板放进去。
//   · 遮罩吃掉外部点击并关闭
//   · 面板定位到触发按钮正下方，放不下就翻到上方
//
// 生命周期：触发按钮的 Tapped 闭包强持有 State（所以 State 不持有 trigger，
// 不形成环）；浮层与定时器只拿 weak_ptr。关闭时清空浮层并断开 State 对面板的引用。
#pragma once

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ui.h"

namespace ui
{

// 窗口提供的浮层宿主
struct DropdownHost
{
    ctl::Grid root{ nullptr };    // 窗口根 Grid：坐标参照 + 实际尺寸
    ctl::Grid layer{ nullptr };   // 浮层容器：铺满窗口、初始 Collapsed
};

class Dropdown
{
public:
    struct State
    {
        DropdownHost host;
        std::vector<std::wstring> labels;
        int selected = 0;
        double width = 160.0;
        double height = 32.0;

        // 只保存触发按钮里的文字块，不保存按钮本身（避免 State <-> Button 成环）
        ctl::TextBlock valueText{ nullptr };

        ctl::Grid overlay{ nullptr };
        ctl::Border panel{ nullptr };
        xaml::Media::TranslateTransform shift{ nullptr };
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer timer{ nullptr };

        int elapsed_ms = 0;
        bool animating = false;
        bool open = false;
        static constexpr int kDurationMs = 220;

        std::function<void(int)> on_change;
    };

    static void close_popup(State& s)
    {
        s.open = false;
        s.animating = false;
        if (s.timer) { s.timer.Stop(); }
        if (s.host.layer)
        {
            s.host.layer.Children().Clear();
            s.host.layer.Visibility(xaml::Visibility::Collapsed);
        }
        s.overlay = nullptr;
        s.panel = nullptr;
        s.shift = nullptr;
    }

    static Dropdown Make(std::vector<std::wstring> labels, int selected,
                         std::function<void(int)> on_change,
                         DropdownHost host,
                         double width = 160.0,
                         double height = ui::theme::control_height)
    {
        auto c = app::appearance::colors();
        auto st = std::make_shared<State>();
        st->host = host;
        st->labels = std::move(labels);
        st->selected = (selected >= 0 && selected < static_cast<int>(st->labels.size()))
                           ? selected : 0;
        st->width = width;
        st->height = height;
        st->on_change = std::move(on_change);

        // ---- 触发按钮：圆角框 + 当前值 + 下拉箭头 ----
        auto valueText = Text(st->labels.empty() ? L"" : st->labels[st->selected], 14, 400);
        valueText.Foreground(Brush(c.text_primary));
        valueText.VerticalAlignment(xaml::VerticalAlignment::Center);
        valueText.TextWrapping(xaml::TextWrapping::NoWrap);
        valueText.TextTrimming(xaml::TextTrimming::CharacterEllipsis);
        valueText.Margin({ 12, 0, 0, 0 });

        auto chevron = ctl::FontIcon();
        chevron.Glyph(L"\uE70D");   // ChevronDown
        chevron.FontFamily(media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
        chevron.FontSize(12);
        chevron.Foreground(Brush(c.text_secondary));
        chevron.VerticalAlignment(xaml::VerticalAlignment::Center);
        chevron.HorizontalAlignment(xaml::HorizontalAlignment::Right);
        chevron.Margin({ 0, 0, 10, 0 });
        chevron.IsHitTestVisible(false);

        auto grid = ctl::Grid();
        xaml::GridLength starL{ 1, xaml::GridUnitType::Star };
        xaml::GridLength autoL{ 0, xaml::GridUnitType::Auto };
        ctl::ColumnDefinition col0;
        col0.Width(starL);
        ctl::ColumnDefinition col1;
        col1.Width(autoL);
        grid.ColumnDefinitions().Append(col0);
        grid.ColumnDefinitions().Append(col1);
        valueText.HorizontalAlignment(xaml::HorizontalAlignment::Left);
        ctl::Grid::SetColumn(valueText, 0);
        grid.Children().Append(valueText);
        ctl::Grid::SetColumn(chevron, 1);
        grid.Children().Append(chevron);

        auto trigger = ctl::Border();
        trigger.Width(width);
        trigger.Height(height);
        const double rControl = app::appearance::radius_control();
        trigger.CornerRadius({ rControl, rControl, rControl, rControl });
        trigger.BorderThickness({ 1, 1, 1, 1 });
        trigger.BorderBrush(Brush(c.control_border));
        trigger.Child(grid);
        AttachHoverPress(trigger, c.control_bg, c.control_bg_hover, c.control_bg_pressed);
        st->valueText = valueText;

        // 定时器：State 持有，Tick 只拿 weak_ptr
        st->timer = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread().CreateTimer();
        st->timer.Interval(winrt::Windows::Foundation::TimeSpan{ std::chrono::milliseconds{ 16 } });
        std::weak_ptr<State> weak = st;
        st->timer.Tick([weak](winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer const& timer,
                              winrt::Windows::Foundation::IInspectable const&)
        {
            auto s = weak.lock();
            if (!s)
            {
                timer.Stop();
                return;
            }
            if (!s->animating || !s->panel || !s->shift)
            {
                timer.Stop();
                return;
            }
            s->elapsed_ms += 16;
            double t = static_cast<double>(s->elapsed_ms) / State::kDurationMs;
            if (t > 1.0) { t = 1.0; }
            double f = 1.0 - t;
            double e = 1.0 - f * f * f;   // decelerate
            s->panel.Opacity(0.15 + 0.85 * e);
            s->shift.Y(-4.0 * (1.0 - e));
            if (t >= 1.0)
            {
                s->animating = false;
                timer.Stop();
                s->panel.Opacity(1.0);
                s->shift.Y(0.0);
            }
        });

        // 点击触发按钮 -> 展开浮层
        trigger.Tapped([st](winrt::Windows::Foundation::IInspectable const& sender,
                            xaml::Input::TappedRoutedEventArgs const&)
        {
            auto border = sender.try_as<ctl::Border>();
            if (!border) { return; }
            if (st->open)
            {
                close_popup(*st);
                return;
            }
            open_popup(st, border);
        });

        Dropdown d;
        d.trigger_ = trigger;
        d.state_ = st;
        return d;
    }

    static void open_popup(std::shared_ptr<State> const& st, ctl::Border const& trigger)
    {
        if (!st || !trigger || !st->host.root || !st->host.layer)
        {
            return;
        }
        close_popup(*st);
        // 清掉上一次残留（同一层可能被别的下拉框用过）
        st->host.layer.Children().Clear();

        auto c = app::appearance::colors();
        const bool win10_style = app::appearance::is_win10();
        std::weak_ptr<State> weak = st;

        // ---- 全窗口透明遮罩：点外面关闭 ----
        auto overlay = ctl::Grid();
        overlay.Background(Brush(winrt::Windows::UI::Colors::Transparent()));
        overlay.HorizontalAlignment(xaml::HorizontalAlignment::Stretch);
        overlay.VerticalAlignment(xaml::VerticalAlignment::Stretch);
        overlay.Tapped([weak](winrt::Windows::Foundation::IInspectable const&,
                              xaml::Input::TappedRoutedEventArgs const& e)
        {
            e.Handled(true);
            if (auto s = weak.lock()) { close_popup(*s); }
        });

        // ---- 面板 ----
        constexpr double kItemHeight = 32.0;
        constexpr double kPadV = 4.0;
        const double w = st->width;
        const double h = st->labels.size() * kItemHeight + kPadV * 2.0;

        auto panel = ctl::Border();
        panel.Width(w);
        panel.Height(h);
        const double rPanel = win10_style ? 4.0 : 6.0;
        panel.CornerRadius({ rPanel, rPanel, rPanel, rPanel });
        panel.Background(Brush(c.flyout_bg));
        panel.BorderBrush(Brush(c.flyout_border));
        panel.BorderThickness({ 1, 1, 1, 1 });
        panel.Padding({ 0, kPadV, 0, kPadV });
        panel.HorizontalAlignment(xaml::HorizontalAlignment::Left);
        panel.VerticalAlignment(xaml::VerticalAlignment::Top);
        panel.Tapped([](winrt::Windows::Foundation::IInspectable const&,
                        xaml::Input::TappedRoutedEventArgs const& e)
        {
            e.Handled(true);
        });
        auto shift = xaml::Media::TranslateTransform();
        panel.RenderTransform(shift);
        panel.Opacity(1.0);

        auto items = ctl::StackPanel();
        items.Spacing(0);
        panel.Child(items);

        xaml::GridLength starL{ 1, xaml::GridUnitType::Star };
        xaml::GridLength autoL{ 0, xaml::GridUnitType::Auto };

        // ---- 每个选项 ----
        for (size_t i = 0; i < st->labels.size(); ++i)
        {
            const bool isSel = (static_cast<int>(i) == st->selected);
            auto row = ctl::Border();
            row.Height(kItemHeight);
            row.Margin({ 4, 0, 4, 0 });
            const double rItem = app::appearance::radius_control();
            row.CornerRadius({ rItem, rItem, rItem, rItem });
            row.Padding({ 8, 0, 8, 0 });

            auto tx = Text(st->labels[i], 14, (isSel && !win10_style) ? 600 : 400);
            tx.Foreground(Brush(c.text_primary));
            tx.VerticalAlignment(xaml::VerticalAlignment::Center);
            tx.TextWrapping(xaml::TextWrapping::NoWrap);
            tx.TextTrimming(xaml::TextTrimming::CharacterEllipsis);

            auto line = ctl::Grid();
            ctl::ColumnDefinition lc0;
            lc0.Width(starL);
            ctl::ColumnDefinition lc1;
            lc1.Width(autoL);
            line.ColumnDefinitions().Append(lc0);
            line.ColumnDefinitions().Append(lc1);
            ctl::Grid::SetColumn(tx, 0);
            line.Children().Append(tx);

            if (isSel)
            {
                auto ck = ctl::FontIcon();
                ck.Glyph(L"\uE73E");   // CheckMark
                ck.FontFamily(media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
                ck.FontSize(13);
                ck.Foreground(Brush(c.accent));
                ck.VerticalAlignment(xaml::VerticalAlignment::Center);
                ck.Margin({ 8, 0, 0, 0 });
                ctl::Grid::SetColumn(ck, 1);
                line.Children().Append(ck);
            }
            row.Child(line);

            // Win10：实心菜单，选中只靠勾选标记，没有强调色底
            winrt::Windows::UI::Color normal = (isSel && !win10_style)
                ? MixColor(c.flyout_bg, c.accent, 0.14)
                : winrt::Windows::UI::Colors::Transparent();
            winrt::Windows::UI::Color hover = (isSel && !win10_style)
                ? MixColor(c.flyout_bg, c.accent, 0.24)
                : c.control_bg_hover;
            winrt::Windows::UI::Color pressed = (isSel && !win10_style)
                ? MixColor(c.flyout_bg, c.accent, 0.32)
                : c.control_bg_pressed;
            AttachHoverPress(row, normal, hover, pressed);

            const int idx = static_cast<int>(i);
            row.Tapped([weak, idx](winrt::Windows::Foundation::IInspectable const&,
                                   xaml::Input::TappedRoutedEventArgs const& e)
            {
                e.Handled(true);
                auto s = weak.lock();
                if (!s) { return; }
                if (idx < 0 || idx >= static_cast<int>(s->labels.size())) { return; }
                const bool changed = (idx != s->selected);
                s->selected = idx;
                if (s->valueText)
                {
                    s->valueText.Text(winrt::hstring(s->labels[idx]));
                }
                auto cb = s->on_change;
                close_popup(*s);
                if (changed && cb) { cb(idx); }
            });
            items.Children().Append(row);
        }

        overlay.Children().Append(panel);
        st->host.layer.Children().Append(overlay);
        st->host.layer.Visibility(xaml::Visibility::Visible);

        // ---- 定位：默认贴在触发按钮下方 4px，放不下就翻到上方 ----
        double ax = 0.0, ay = 0.0, aw = trigger.ActualWidth(), ah = trigger.ActualHeight();
        if (auto fe = trigger.try_as<xaml::FrameworkElement>())
        {
            auto pt = fe.TransformToVisual(st->host.root).TransformPoint({ 0, 0 });
            ax = pt.X;
            ay = pt.Y;
            if (fe.ActualWidth() > 0) { aw = fe.ActualWidth(); }
            if (fe.ActualHeight() > 0) { ah = fe.ActualHeight(); }
        }
        double rootW = st->host.root.ActualWidth();
        double rootH = st->host.root.ActualHeight();
        if (rootW <= 1.0) { rootW = 900.0; }
        if (rootH <= 1.0) { rootH = 720.0; }
        (void)aw;

        double x = ax;
        double y = ay + ah + 4.0;
        if (y + h > rootH - 8.0)
        {
            y = ay - h - 4.0;      // 下方放不下 -> 翻到上方
        }
        if (y + h > rootH - 8.0) { y = rootH - h - 8.0; }
        if (y < 8.0) { y = 8.0; }
        if (x + w > rootW - 8.0) { x = rootW - w - 8.0; }
        if (x < 8.0) { x = 8.0; }
        panel.Margin({ x, y, 0, 0 });

        st->overlay = overlay;
        st->panel = panel;
        st->shift = shift;
        st->open = true;

        // ---- 展开动画：淡入 + 4px 下滑，220ms decelerate ----
        if (app::settings().animations)
        {
            st->elapsed_ms = 0;
            st->animating = true;
            panel.Opacity(0.15);
            shift.Y(-4.0);
            st->timer.Stop();
            st->timer.Start();
        }
        else
        {
            st->animating = false;
            panel.Opacity(1.0);
            shift.Y(0.0);
        }
    }

    ui::ctl::Border trigger() const { return trigger_; }
    // 设置行直接收 UIElement，省得每处都写 .trigger()
    operator xaml::UIElement() const { return trigger_; }
    int selected() const { return state_ ? state_->selected : 0; }

    // 程序里改选项（不触发 on_change）；用于引导页切步骤时重填列表
    void set_items(std::vector<std::wstring> labels, int selected)
    {
        if (!state_) { return; }
        if (state_->open) { close_popup(*state_); }
        state_->labels = std::move(labels);
        state_->selected = (selected >= 0 && selected < static_cast<int>(state_->labels.size()))
                               ? selected : 0;
        if (state_->valueText)
        {
            state_->valueText.Text(winrt::hstring(
                state_->labels.empty() ? L"" : state_->labels[state_->selected]));
        }
    }

private:
    ctl::Border trigger_{ nullptr };
    std::shared_ptr<State> state_;
};

}  // namespace ui
