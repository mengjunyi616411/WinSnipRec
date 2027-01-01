// segmented.h —— 截图 / 录屏 分段切换
//
// 照 Python 版 winsnip/ui/widgets.py 的 SegmentedControl：
//   item_width=48, height=36, 圆角 4
//   轨道用 toggle_track，选中块 toggle_selected 交叉淡入淡出
//   accent 下划线在选中项之间滑动：400ms，decelerate
//   未选中文字 fg_secondary，选中 accent 且 600 字重
//
// 动画状态放在 shared_ptr<State> 里；定时器由 State 自己持有，Tick 只捕获
// weak_ptr，避免对象销毁后回调悬空（见 hotkey_hint.h 的同类教训）。
#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ui.h"

namespace app
{

class Segmented
{
public:
    struct State
    {
        int current = 0;
        int from = 0;
        int to = 0;
        double item_width = 48.0;
        double height = 36.0;

        ui::ctl::Border root{ nullptr };
        ui::ctl::Grid host{ nullptr };
        ui::ctl::StackPanel row{ nullptr };
        std::vector<ui::ctl::Border> roots;
        std::vector<ui::ctl::Border> pills;
        std::vector<ui::ctl::TextBlock> texts;
        ui::shapes::Rectangle underline{ nullptr };
        ui::xaml::Media::TranslateTransform underlineShift{ nullptr };

        winrt::Windows::UI::Color accent{};
        winrt::Windows::UI::Color fg_secondary{};

        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer timer{ nullptr };
        int elapsed_ms = 0;
        bool animating = false;
        static constexpr int kDurationMs = 400;
        std::function<void(int)> on_change;
    };

    static double ease_out_cubic(double t)
    {
        if (t >= 1.0) { return 1.0; }
        if (t <= 0.0) { return 0.0; }
        double f = 1.0 - t;
        return 1.0 - f * f * f;
    }

    // 按进度 e（0..1）刷新：下划线位置、pill 透明度、文字颜色
    static void apply_progress(State& s, double e)
    {
        const double e2 = ease_out_cubic(e);
        if (s.underlineShift)
        {
            double fromX = (s.from + 0.5) * s.item_width - 10.0;
            double toX = (s.to + 0.5) * s.item_width - 10.0;
            s.underlineShift.X(fromX + (toX - fromX) * e2);
        }
        for (size_t i = 0; i < s.roots.size(); ++i)
        {
            double selectedness = 0.0;
            if (s.from == s.to)
            {
                selectedness = (static_cast<int>(i) == s.to) ? 1.0 : 0.0;
            }
            else if (static_cast<int>(i) == s.from)
            {
                selectedness = 1.0 - e2;
            }
            else if (static_cast<int>(i) == s.to)
            {
                selectedness = e2;
            }
            if (i < s.pills.size())
            {
                s.pills[i].Opacity(selectedness);
            }
            if (i < s.texts.size())
            {
                auto color = ui::MixColor(s.fg_secondary, s.accent, selectedness);
                s.texts[i].Foreground(ui::Brush(color));
                bool on = (static_cast<int>(i) == s.to);
                s.texts[i].FontWeight(winrt::Windows::UI::Text::FontWeight{
                    static_cast<uint16_t>(on ? 600 : 400) });
            }
        }
    }

    static void repaint(State& s)
    {
        s.from = s.current;
        s.to = s.current;
        apply_progress(s, 1.0);
    }

    static void start_underline_animation(const std::shared_ptr<State>& st, int previous, int next)
    {
        if (!st) { return; }
        bool animate = settings().animations && previous != next;
        st->from = previous;
        st->to = next;
        st->elapsed_ms = 0;
        if (!animate)
        {
            st->animating = false;
            st->from = next;
            st->to = next;
            if (st->timer) { st->timer.Stop(); }
            repaint(*st);
            return;
        }
        st->animating = true;
        apply_progress(*st, 0.0);
        if (st->timer)
        {
            st->timer.Stop();
            st->timer.Start();
        }
    }

    static Segmented Make(std::vector<std::wstring> const& labels,
                          int current,
                          double item_width,
                          double height,
                          winrt::Windows::UI::Color accent,
                          winrt::Windows::UI::Color fg_secondary,
                          winrt::Windows::UI::Color track_color,
                          winrt::Windows::UI::Color selected_color,
                          std::function<void(int)> on_change)
    {
        auto st = std::make_shared<State>();
        st->current = current;
        st->from = current;
        st->to = current;
        st->item_width = item_width;
        st->height = height;
        st->accent = accent;
        st->fg_secondary = fg_secondary;
        st->on_change = std::move(on_change);

        // ---- 轨道（圆角底）----
        const bool win10_style = appearance::is_win10();
        const double rControl = appearance::radius_control();
        const double rPill = rControl > 1.0 ? rControl - 1.0 : 0.0;
        auto track = ui::ctl::Border();
        track.Width(item_width * static_cast<double>(labels.size()));
        track.Height(height);
        track.CornerRadius({ rControl, rControl, rControl, rControl });
        track.Background(ui::Brush(track_color));
        st->root = track;

        auto host = ui::ctl::Grid();
        host.Width(item_width * static_cast<double>(labels.size()));
        host.Height(height);
        track.Child(host);
        st->host = host;

        auto row = ui::ctl::StackPanel();
        row.Orientation(ui::ctl::Orientation::Horizontal);
        row.Spacing(0);
        row.Height(height);
        host.Children().Append(row);
        st->row = row;

        // 悬停/按下只叠一点点 alpha（深色叠白，浅色叠黑）
        bool light_ui = fg_secondary.R < 128;
        winrt::Windows::UI::Color hover_tint = light_ui
            ? winrt::Windows::UI::Color{ 12, 0, 0, 0 }
            : winrt::Windows::UI::Color{ 12, 255, 255, 255 };
        winrt::Windows::UI::Color pressed_tint = light_ui
            ? winrt::Windows::UI::Color{ 22, 0, 0, 0 }
            : winrt::Windows::UI::Color{ 22, 255, 255, 255 };

        for (size_t i = 0; i < labels.size(); ++i)
        {
            auto cell = ui::ctl::Grid();
            cell.Width(item_width);
            cell.Height(height);

            // 选中块（toggle_selected），后面用 Opacity 交叉淡入淡出
            auto pill = ui::ctl::Border();
            pill.Width(item_width - 2.0);
            pill.Height(height - 2.0);
            pill.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
            pill.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
            pill.CornerRadius({ rPill, rPill, rPill, rPill });
            pill.Background(ui::Brush(selected_color));
            pill.Opacity(static_cast<int>(i) == current ? 1.0 : 0.0);
            pill.IsHitTestVisible(false);
            cell.Children().Append(pill);

            auto tx = ui::Text(labels[i], 14, 400);
            tx.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
            tx.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
            cell.Children().Append(tx);

            auto border = ui::ctl::Border();
            border.Width(item_width);
            border.Height(height);
            border.CornerRadius({ rControl, rControl, rControl, rControl });
            border.Child(cell);
            ui::AttachHoverPress(border, winrt::Windows::UI::Colors::Transparent(),
                                 hover_tint, pressed_tint);
            row.Children().Append(border);

            st->roots.push_back(border);
            st->pills.push_back(pill);
            st->texts.push_back(tx);
        }

        // ---- 滑动的 accent 下划线：20×3，圆角 1.5，底部留 1px ----
        auto underline = ui::shapes::Rectangle();
        underline.Width(20);
        underline.Height(3);
        underline.RadiusX(1.5);
        underline.RadiusY(1.5);
        underline.Fill(ui::Brush(accent));
        underline.HorizontalAlignment(ui::xaml::HorizontalAlignment::Left);
        underline.VerticalAlignment(ui::xaml::VerticalAlignment::Top);
        underline.Margin({ 0, height - 4.0, 0, 0 });
        underline.IsHitTestVisible(false);
        // Windows 10 的截图工具没有这条蓝条，只靠选中块和文字颜色区分
        if (win10_style) { underline.Visibility(ui::xaml::Visibility::Collapsed); }
        auto shift = ui::xaml::Media::TranslateTransform();
        underline.RenderTransform(shift);
        host.Children().Append(underline);
        st->underline = underline;
        st->underlineShift = shift;

        // ---- 点击：开始滑动 + 通知模式切换 ----
        for (size_t i = 0; i < st->roots.size(); ++i)
        {
            auto idx = static_cast<int>(i);
            st->roots[i].Tapped(
                [st, idx](winrt::Windows::Foundation::IInspectable const&,
                          ui::xaml::Input::TappedRoutedEventArgs const&)
            {
                if (st->current == idx)
                {
                    return;
                }
                int previous = st->current;
                st->current = idx;
                start_underline_animation(st, previous, idx);
                if (st->on_change) { st->on_change(idx); }
            });
        }

        // ---- 定时器：State 持有定时器，Tick 只拿 weak_ptr ----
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
            if (!s->animating)
            {
                timer.Stop();
                return;
            }
            s->elapsed_ms += 16;
            double e = static_cast<double>(s->elapsed_ms) / State::kDurationMs;
            if (e >= 1.0)
            {
                e = 1.0;
                s->animating = false;
                s->from = s->to;
                timer.Stop();
            }
            apply_progress(*s, e);
        });

        repaint(*st);

        Segmented s;
        s.root_ = track;
        s.state_ = st;
        return s;
    }

    ui::ctl::Border root() const { return root_; }
    int current() const { return state_ ? state_->current : 0; }

    // 程序里改选中（不触发 on_change，不做动画）
    void set_current(int index)
    {
        if (!state_ || index < 0 || index >= static_cast<int>(state_->roots.size()))
        {
            return;
        }
        state_->animating = false;
        if (state_->timer) { state_->timer.Stop(); }
        state_->current = index;
        repaint(*state_);
    }

private:
    ui::ctl::Border root_{ nullptr };
    std::shared_ptr<State> state_;
};

}  // namespace app
