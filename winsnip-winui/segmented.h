// segmented.h —— 截图 / 录屏 分段切换
//
// 照 Python 版 winsnip/ui/widgets.py 的 SegmentedControl：
//   item_width=48, height=36
//   选中项：底部 2px accent 下划线 + 文字改 accent 色 + 加粗
//   未选中：文字 text_secondary
//
// 不用 ctl::ToggleSwitch / RadioButton —— 它们的模板要 XamlControlsResources
// （见 docs/winui3-gotchas.md），这里全自绘。
//
// 状态放在 shared_ptr<State> 里由所有 Tapped lambda 共享，
// 不能捕获 this —— Segmented 是值类型，拷走后 this 就失效了。
#pragma once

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
        std::vector<ui::ctl::Border> roots;
        std::vector<ui::ctl::TextBlock> texts;
        std::vector<ui::shapes::Rectangle> underlines;
        winrt::Windows::UI::Color accent{};
        winrt::Windows::UI::Color fg_secondary{};
        std::function<void(int)> on_change;
    };

    static Segmented Make(std::vector<std::wstring> const& labels,
                          int current,
                          double item_width,
                          double height,
                          winrt::Windows::UI::Color accent,
                          winrt::Windows::UI::Color fg_secondary,
                          std::function<void(int)> on_change)
    {
        auto st = std::make_shared<State>();
        st->current = current;
        st->accent = accent;
        st->fg_secondary = fg_secondary;
        st->on_change = std::move(on_change);

        auto host = ui::ctl::StackPanel();
        host.Orientation(ui::ctl::Orientation::Horizontal);
        host.Spacing(0);
        host.Height(height);

        for (size_t i = 0; i < labels.size(); ++i)
        {
            auto grid = ui::ctl::Grid();
            grid.Width(item_width);
            grid.Height(height);

            auto tx = ui::Text(labels[i], 14, 400);
            tx.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
            tx.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
            grid.Children().Append(tx);

            auto line = ui::shapes::Rectangle();
            line.Height(2);
            line.Width(item_width - 16);
            line.Fill(ui::Brush(accent));
            line.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
            line.VerticalAlignment(ui::xaml::VerticalAlignment::Bottom);
            line.Opacity(0.0);
            line.RadiusX(1);
            line.RadiusY(1);
            grid.Children().Append(line);

            auto border = ui::ctl::Border();
            border.Width(item_width);
            border.Height(height);
            border.CornerRadius({ 4, 4, 4, 4 });
            border.Background(ui::Brush(winrt::Windows::UI::Colors::Transparent()));
            border.Child(grid);

            host.Children().Append(border);

            st->roots.push_back(border);
            st->texts.push_back(tx);
            st->underlines.push_back(line);
        }

        // 统一定义"按当前下标刷新外观"
        auto repaint = [](std::shared_ptr<State> s)
        {
            for (size_t i = 0; i < s->roots.size(); ++i)
            {
                bool on = (static_cast<int>(i) == s->current);
                s->underlines[i].Opacity(on ? 1.0 : 0.0);
                s->texts[i].Foreground(ui::Brush(on ? s->accent : s->fg_secondary));
                s->texts[i].FontWeight(
                    winrt::Windows::UI::Text::FontWeight{
                        static_cast<uint16_t>(on ? 600 : 400) });
            }
        };
        repaint(st);

        for (size_t i = 0; i < st->roots.size(); ++i)
        {
            auto idx = static_cast<int>(i);
            st->roots[i].Tapped(
                [st, repaint, idx](winrt::Windows::Foundation::IInspectable const&,
                                   ui::xaml::Input::TappedRoutedEventArgs const&)
            {
                if (st->current == idx)
                {
                    return;
                }
                st->current = idx;
                repaint(st);
                if (st->on_change) { st->on_change(idx); }
            });
        }

        Segmented s;
        s.root_ = host;
        s.state_ = st;
        return s;
    }

    ui::ctl::StackPanel root() const { return root_; }
    int current() const { return state_ ? state_->current : 0; }

    // 程序里改选中（不触发 on_change）
    void set_current(int index)
    {
        if (!state_ || index < 0 || index >= static_cast<int>(state_->roots.size()))
        {
            return;
        }
        state_->current = index;
        for (size_t i = 0; i < state_->roots.size(); ++i)
        {
            bool on = (static_cast<int>(i) == index);
            state_->underlines[i].Opacity(on ? 1.0 : 0.0);
            state_->texts[i].Foreground(ui::Brush(on ? state_->accent : state_->fg_secondary));
            state_->texts[i].FontWeight(
                winrt::Windows::UI::Text::FontWeight{ static_cast<uint16_t>(on ? 600 : 400) });
        }
    }

private:
    ui::ctl::StackPanel root_{ nullptr };
    std::shared_ptr<State> state_;
};

}  // namespace app
