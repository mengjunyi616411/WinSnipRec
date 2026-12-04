// hotkey_hint.h —— 主界面中央的快捷键提示
//
// 照 Python 版 winsnip/ui/main_window.py 的 HotkeyHint（166 行自绘）：
//
//   两行：
//     primary    字号 14，行高 26，内嵌 logo 14×14，颜色 text_primary，logo 用 accent
//     secondary  字号 12，行高 22，内嵌 logo 12×12，颜色 text_secondary
//   行间距 6px，整体水平居中
//
//   logo 是 Windows 标志：四格方块，间距 = 宽度的 9%
//   文本里 "按下 {win} 开始截图" 的 {win} 会被换成 logo
//
//   切换动效（Fluent content transition，300ms）：
//     前 38%：旧的淡出（透明度 1→0）并上移 0→-6px
//     后 62%：新的淡入（0→1）并从 +8px 落到 0
//
// Qt 版是 paintEvent 手绘；这里用 XAML 元素组合 + DispatcherQueueTimer
// 改 Opacity / TranslateTransform.Y。不用 Storyboard —— 那也要
// XamlControlsResources（见 docs/winui3-gotchas.md）。
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ui.h"

namespace app
{

class HotkeyHint
{
public:
    // 四格 Windows 标志
    static ui::ctl::Grid MakeLogo(double size, winrt::Windows::UI::Color color)
    {
        auto grid = ui::ctl::Grid();
        grid.Width(size);
        grid.Height(size);
        grid.VerticalAlignment(ui::xaml::VerticalAlignment::Center);

        // 两列两行，间距 = size * 0.09
        double gap = size * 0.09;
        double pane = (size - gap) / 2.0;
        ui::xaml::GridLength l1{ pane, ui::xaml::GridUnitType::Pixel };
        ui::xaml::GridLength l2{ gap, ui::xaml::GridUnitType::Pixel };
        ui::ctl::ColumnDefinition c0; c0.Width(l1);
        ui::ctl::ColumnDefinition c1; c1.Width(l2);
        ui::ctl::ColumnDefinition c2; c2.Width(l1);
        grid.ColumnDefinitions().Append(c0);
        grid.ColumnDefinitions().Append(c1);
        grid.ColumnDefinitions().Append(c2);
        ui::ctl::RowDefinition r0; r0.Height(l1);
        ui::ctl::RowDefinition r1; r1.Height(l2);
        ui::ctl::RowDefinition r2; r2.Height(l1);
        grid.RowDefinitions().Append(r0);
        grid.RowDefinitions().Append(r1);
        grid.RowDefinitions().Append(r2);

        int positions[4][2] = { {0, 0}, {2, 0}, {0, 2}, {2, 2} };
        for (auto const& pos : positions)
        {
            auto rect = ui::shapes::Rectangle();
            rect.Fill(ui::Brush(color));
            ui::ctl::Grid::SetColumn(rect, pos[0]);
            ui::ctl::Grid::SetRow(rect, pos[1]);
            grid.Children().Append(rect);
        }
        return grid;
    }

private:
    struct State
    {
        // 水平排列的一行：文字 / logo / 文字 ... 交替
        // 用 vector<pair<bool,string>>：true = logo，false = 文本
        using Piece = std::pair<bool, std::wstring>;
        using Line = std::vector<Piece>;

        std::vector<Line> current;
        std::vector<Line> pending;
        bool animating = false;

        double t = 1.0;                     // 0..1 时间轴
        ui::ctl::StackPanel root{ nullptr };
        ui::ctl::StackPanel lineBox{ nullptr };   // 装两行
        ui::xaml::Media::TranslateTransform shift{ nullptr };

        std::wstring primary;
        std::wstring secondary;
        winrt::Windows::UI::Color fg_primary{};
        winrt::Windows::UI::Color fg_secondary{};
        winrt::Windows::UI::Color accent{};
        bool motion = true;
    };

    // 把 "按下 {win} 开始截图" 拆成 [文本][logo][文本]
    static State::Line parse_line(std::wstring const& text)
    {
        State::Line out;
        constexpr wchar_t const* kTag = L"{win}";
        size_t pos = 0;
        while (pos <= text.size())
        {
            auto hit = text.find(kTag, pos);
            if (hit == std::wstring::npos)
            {
                if (pos < text.size())
                {
                    out.emplace_back(false, text.substr(pos));
                }
                break;
            }
            if (hit > pos)
            {
                out.emplace_back(false, text.substr(pos, hit - pos));
            }
            out.emplace_back(true, std::wstring{});
            pos = hit + 4;
        }
        return out;
    }

    // 按当前状态把 root 的行重新搭出来
    static void rebuild(std::shared_ptr<State> st, std::vector<State::Line> const& lines)
    {
        st->lineBox.Children().Clear();
        for (size_t li = 0; li < lines.size(); ++li)
        {
            auto const& line = lines[li];
            if (line.empty())
            {
                // 空行当占位
                auto spacer = ui::ctl::Border();
                spacer.Height(li == 0 ? 26 : 22);
                st->lineBox.Children().Append(spacer);
                continue;
            }

            bool primary = (li == 0);
            double font = primary ? 14 : 12;
            double height = primary ? 26 : 22;
            double logo_size = primary ? 14 : 12;
            auto color = primary ? st->fg_primary : st->fg_secondary;
            auto logo_color = primary ? st->accent : st->fg_secondary;

            auto row = ui::ctl::StackPanel();
            row.Orientation(ui::ctl::Orientation::Horizontal);
            row.Spacing(2);
            row.Height(height);
            row.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);

            for (auto const& [is_logo, value] : line)
            {
                if (is_logo)
                {
                    row.Children().Append(MakeLogo(logo_size, logo_color));
                }
                else
                {
                    auto t = ui::Text(value, font, primary ? 400 : 400);
                    t.Foreground(ui::Brush(color));
                    t.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
                    row.Children().Append(t);
                }
            }
            st->lineBox.Children().Append(row);
        }
    }

    // 按 t 算 (透明度, 垂直偏移)
    static void apply_phase(std::shared_ptr<State> st)
    {
        constexpr double kOut = 0.38;
        double opacity = 1.0;
        double offset = 0.0;
        if (st->t < kOut)
        {
            double k = st->t / kOut;
            opacity = (k >= 1.0) ? 0.0 : (1.0 - k);
            offset = -6.0 * k;
        }
        else
        {
            double k = (st->t - kOut) / (1.0 - kOut);
            if (k > 1.0) { k = 1.0; }
            opacity = k;
            offset = 8.0 * (1.0 - k);
        }
        st->root.Opacity(opacity);
        if (st->shift)
        {
            st->shift.Y(offset);
        }
    }

public:
    // 构建。primary / secondary 里可以用 {win} 表示 Windows logo。
    static HotkeyHint Make(std::wstring primary,
                           std::wstring secondary,
                           winrt::Windows::UI::Color fg_primary,
                           winrt::Windows::UI::Color fg_secondary,
                           winrt::Windows::UI::Color accent,
                           bool motion)
    {
        auto st = std::make_shared<State>();
        st->primary = primary;
        st->secondary = secondary;
        st->fg_primary = fg_primary;
        st->fg_secondary = fg_secondary;
        st->accent = accent;
        st->motion = motion;

        auto box = ui::ctl::StackPanel();
        box.Spacing(6);
        box.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
        box.VerticalAlignment(ui::xaml::VerticalAlignment::Center);

        st->lineBox = box;

        // 位移用 TranslateTransform
        auto shift = ui::xaml::Media::TranslateTransform();
        box.RenderTransform(shift);
        st->shift = shift;

        st->current = { parse_line(primary), parse_line(secondary) };
        rebuild(st, st->current);

        HotkeyHint h;
        h.root_ = box;
        h.state_ = st;
        return h;
    }

    ui::ctl::StackPanel root() const { return root_; }

    // 换提示。animate 时走 300ms 的 Fluent content transition。
    void set_hint(std::wstring primary, std::wstring secondary, bool animate = true)
    {
        auto st = state_;
        if (!st)
        {
            return;
        }
        auto next = std::vector<State::Line>{ parse_line(primary), parse_line(secondary) };
        if (next == st->current && !st->animating)
        {
            return;
        }
        st->primary = primary;
        st->secondary = secondary;

        auto& cfg = settings();
        bool want_anim = animate && st->motion && cfg.animations;

        if (!want_anim || st->current.empty())
        {
            st->animating = false;
            st->current = next;
            st->pending.clear();
            st->t = 1.0;
            rebuild(st, st->current);
            st->root.Opacity(1.0);
            if (st->shift) { st->shift.Y(0.0); }
            return;
        }

        // 动画：同一时间轴，38% 处换文本
        st->pending = next;
        st->animating = true;
        st->t = 0.0;
        apply_phase(st);

        using namespace winrt::Windows::Foundation;
        auto timer = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread()
                         .CreateTimer();
        timer.Interval(TimeSpan{ std::chrono::milliseconds{ 16 } });
        auto elapsed = std::make_shared<int>(0);
        constexpr int kTotalMs = 300;
        constexpr double kOut = 0.38;

        timer.Tick([st, timer, elapsed](auto const&, auto const&)
        {
            *elapsed += 16;
            double t = static_cast<double>(*elapsed) / kTotalMs;
            if (t > 1.0) { t = 1.0; }
            st->t = t;

            // 过了 38% 就把文本换掉（只换一次）
            if (!st->pending.empty() && t >= kOut)
            {
                st->current = st->pending;
                st->pending.clear();
                rebuild(st, st->current);
            }
            apply_phase(st);

            if (t >= 1.0)
            {
                st->animating = false;
                timer.Stop();
            }
        });
        timer.Start();
    }

private:
    ui::ctl::StackPanel root_{ nullptr };
    std::shared_ptr<State> state_;
};

}  // namespace app
