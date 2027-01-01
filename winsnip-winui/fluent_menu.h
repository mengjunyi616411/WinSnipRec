// fluent_menu.h —— 自绘 Fluent 菜单（替代原生 TrackPopupMenu）
//
// 照 Python 版 winsnip/ui/widgets.py 的 FluentMenu（244 行）+ PopupMenuItem（119 行）。
//
// 为什么不继续用原生 TrackPopupMenu：
//   外观完全不同 —— 原生是 Win32 经典菜单（灰底、直角、系统字体），
//   Python 版是 Fluent flyout（圆角 8、半透明、accent 竖条、悬停圆角高亮）。
//   这是主界面上最显眼的观感差距。
//
// 实现方式：窗口内的绝对定位浮层，不新开 Window。
//   · 一个铺满窗口的 Canvas 当遮罩（点外面关闭）
//   · 菜单本体是 Border，圆角 8，深色半透明底
//   · 每一项自绘：高 34、圆角 5、悬停底色、左侧 accent 竖条、右侧勾选
//
// 参数逐项照抄 Python 版（见下面注释里的数值）。
#pragma once

#include <functional>
#include <memory>
#include <chrono>
#include <string>
#include <vector>

#include <winrt/Microsoft.UI.Composition.h>
#include <winrt/Microsoft.UI.Xaml.Hosting.h>

#include "ui.h"

namespace app
{

struct MenuEntry
{
    std::wstring label;
    std::wstring glyph;          // Segoe Fluent Icons 码位；空则不留图标位
    bool checked = false;
    bool enabled = true;
    bool separator = false;      // true 时只画分隔线
    bool radio = false;          // 单选组：不画右侧对号（左蓝条已是选中标记）
    std::function<void()> on_activate;
};

class FluentMenu
{
public:
    struct State
    {
        ui::ctl::Grid overlay{ nullptr };        // 铺满窗口的遮罩
        ui::ctl::Border panel{ nullptr };        // 菜单本体
        ui::ctl::StackPanel items{ nullptr };
        std::vector<MenuEntry> entries;
        std::shared_ptr<bool> closed = std::make_shared<bool>(false);

        // 打开动画：淡入 + 从下方 8px 上移，180ms
        ui::xaml::Media::TranslateTransform shift{ nullptr };
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer timer{ nullptr };
        int elapsed_ms = 0;
        bool animating = false;

        // 关闭时断开循环引用：行 / 遮罩的事件闭包持有 State，
        // State 又持有 items / panel（面板是行的祖先）。不清理的话每次
        // 开关菜单都会把整棵菜单树留在内存里。
        void dismiss()
        {
            animating = false;
            if (timer) { timer.Stop(); }
            items = nullptr;
            panel = nullptr;
            shift = nullptr;
        }
    };

    // 构建。overlay 要加到窗口根 Grid 的最上层（跨所有行）。
    static FluentMenu Make(std::vector<MenuEntry> entries,
                           winrt::Windows::UI::Color panel_bg,
                           winrt::Windows::UI::Color fg,
                           winrt::Windows::UI::Color fg_disabled,
                           winrt::Windows::UI::Color accent,
                           winrt::Windows::UI::Color hover_bg,
                           winrt::Windows::UI::Color sep_color,
                           std::function<void()> on_close)
    {
        auto st = std::make_shared<State>();
        st->entries = entries;
        const bool win10_style = app::appearance::is_win10();
        const double rPanel = app::appearance::radius_flyout();
        const double rItem = win10_style ? 2.0 : 5.0;

        // ---- 遮罩：铺满，点一下就关 ----
        auto overlay = ui::ctl::Grid();
        overlay.Background(ui::Brush(winrt::Windows::UI::Colors::Transparent()));
        overlay.Width(10000);    // 足够覆盖，实际由 Grid 拉伸
        overlay.Height(10000);
        overlay.HorizontalAlignment(ui::xaml::HorizontalAlignment::Stretch);
        overlay.VerticalAlignment(ui::xaml::VerticalAlignment::Stretch);
        overlay.Tapped([st, on_close](winrt::Windows::Foundation::IInspectable const&,
                                      ui::xaml::Input::TappedRoutedEventArgs const&)
        {
            *st->closed = true;
            if (on_close) { on_close(); }
            st->dismiss();
        });

        // ---- 菜单面板 ----
        auto panel = ui::ctl::Border();
        panel.CornerRadius({ rPanel, rPanel, rPanel, rPanel });
        panel.Background(ui::Brush(panel_bg));
        panel.Padding({ 0, 4, 0, 4 });
        panel.HorizontalAlignment(ui::xaml::HorizontalAlignment::Left);
        panel.VerticalAlignment(ui::xaml::VerticalAlignment::Top);
        // 面板本身吃掉点击，否则点菜单会穿透到遮罩把菜单关掉
        panel.Tapped([](winrt::Windows::Foundation::IInspectable const&,
                        ui::xaml::Input::TappedRoutedEventArgs const&) {});
        auto shift = ui::xaml::Media::TranslateTransform();
        shift.Y(8.0);
        panel.RenderTransform(shift);
        panel.Opacity(0.0);
        st->shift = shift;
        st->panel = panel;   // place_at 靠它做打开动画 / 无动画时恢复 Opacity

        auto items = ui::ctl::StackPanel();
        items.Spacing(0);
        items.Width(240);
        panel.Child(items);
        st->items = items;

        // ---- 逐项构建 ----
        for (size_t i = 0; i < st->entries.size(); ++i)
        {
            auto entry = st->entries[i];

            if (entry.separator)
            {
                auto sep = ui::shapes::Rectangle();
                sep.Height(1);
                sep.Fill(ui::Brush(sep_color));
                sep.Margin({ 8, 4, 8, 4 });
                items.Children().Append(sep);
                continue;
            }

            // 高 34（照 Python 版 PopupMenuItem 的 height=34）
            auto row = ui::ctl::Grid();
            row.Height(34);
            row.Padding({ 4, 1, 4, 1 });   // 对应 adjusted(4, 1, -4, -1)

            auto inner = ui::ctl::Border();      // 要圆角，必须是 Border
            inner.CornerRadius({ rItem, rItem, rItem, rItem });
            // checked 项给一层淡淡的底（alpha 0.035）：深色主题叠白，浅色主题叠黑
            bool light_text = fg.R > 127;
            if (entry.checked && entry.enabled)
            {
                inner.Background(ui::Brush(light_text
                    ? winrt::Windows::UI::Color{ 9, 255, 255, 255 }
                    : winrt::Windows::UI::Color{ 9, 0, 0, 0 }));
            }
            else
            {
                inner.Background(ui::Brush(winrt::Windows::UI::Colors::Transparent()));
            }
            row.Children().Append(inner);

            // 内容：竖条 / 图标 / 文字 / 勾选
            auto content = ui::ctl::Grid();
            content.Background(ui::Brush(winrt::Windows::UI::Colors::Transparent()));
            content.HorizontalAlignment(ui::xaml::HorizontalAlignment::Stretch);
            content.VerticalAlignment(ui::xaml::VerticalAlignment::Stretch);
            // 悬停层单独放在内容下面，只动画它的 Opacity，不碰命中测试
            // 也不改内层背景（之前改 Background 触发过 PointerExited 死循环）。
            auto hover_layer = ui::ctl::Border();
            hover_layer.CornerRadius({ rItem, rItem, rItem, rItem });
            hover_layer.Background(ui::Brush(winrt::Windows::UI::Color{ 13,
                hover_bg.R, hover_bg.G, hover_bg.B }));
            hover_layer.Opacity(0.0);
            hover_layer.IsHitTestVisible(false);
            auto layers = ui::ctl::Grid();
            layers.Children().Append(hover_layer);
            layers.Children().Append(content);
            inner.Child(layers);

            ui::ctl::ColumnDefinition c0;   // 竖条 4 + 间隔
            // Win10 没有左侧蓝条，也不需要为它留缩进
            c0.Width(ui::xaml::GridLength{ win10_style ? 8.0 : 18.0, ui::xaml::GridUnitType::Pixel });
            ui::ctl::ColumnDefinition c1;   // 图标
            c1.Width(ui::xaml::GridLength{ 0, ui::xaml::GridUnitType::Auto });
            ui::ctl::ColumnDefinition c2;   // 文字（星号）
            c2.Width(ui::xaml::GridLength{ 1, ui::xaml::GridUnitType::Star });
            ui::ctl::ColumnDefinition c3;   // 勾选
            c3.Width(ui::xaml::GridLength{ 26, ui::xaml::GridUnitType::Pixel });
            content.ColumnDefinitions().Append(c0);
            content.ColumnDefinitions().Append(c1);
            content.ColumnDefinitions().Append(c2);
            content.ColumnDefinitions().Append(c3);

            // 左侧 accent 竖条（x=6, w=4, 高 min(h*0.45, h-8)）
            if (entry.checked && entry.enabled && !win10_style)
            {
                auto bar = ui::shapes::Rectangle();
                bar.Width(4);
                bar.Height(15);   // 34*0.45 ≈ 15
                bar.RadiusX(2);
                bar.RadiusY(2);
                bar.Fill(ui::Brush(accent));
                bar.HorizontalAlignment(ui::xaml::HorizontalAlignment::Left);
                bar.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
                bar.Margin({ 6, 0, 0, 0 });
                ui::ctl::Grid::SetColumn(bar, 0);
                content.Children().Append(bar);
            }

            // 图标 16×16
            if (!entry.glyph.empty())
            {
                auto ic = ui::ctl::FontIcon();
                ic.Glyph(winrt::hstring(entry.glyph));
                ic.FontFamily(ui::media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
                ic.FontSize(16);
                ic.Foreground(ui::Brush(entry.enabled ? fg : fg_disabled));
                ic.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
                ui::ctl::Grid::SetColumn(ic, 1);
                content.Children().Append(ic);
            }

            // 文字 14px
            auto tx = ui::Text(entry.label, 14, 400);
            tx.Foreground(ui::Brush(entry.enabled ? fg : fg_disabled));
            tx.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
            tx.Margin({ entry.glyph.empty() ? 0.0 : 4.0, 0, 0, 0 });
            ui::ctl::Grid::SetColumn(tx, 2);
            content.Children().Append(tx);

            // 右侧勾选（单选组不画）
            if (entry.checked && entry.enabled && (win10_style || !entry.radio))
            {
                auto ck = ui::ctl::FontIcon();
                ck.Glyph(L"\uE73E");   // CheckMark
                ck.FontFamily(ui::media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
                ck.FontSize(16);
                ck.Foreground(ui::Brush(accent));
                ck.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
                ck.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
                ui::ctl::Grid::SetColumn(ck, 3);
                content.Children().Append(ck);
            }

            // 悬停 / 点击
            if (entry.enabled)
            {
                // 悬停淡入 100ms / 淡出 140ms
                auto hover_visual = winrt::Microsoft::UI::Xaml::Hosting::ElementCompositionPreview
                                        ::GetElementVisual(hover_layer);
                auto compositor = hover_visual.Compositor();
                auto animate_hover = [hover_visual, compositor](float target, int ms)
                {
                    auto anim = compositor.CreateScalarKeyFrameAnimation();
                    anim.InsertKeyFrame(1.0f, target);
                    anim.Duration(winrt::Windows::Foundation::TimeSpan{
                        std::chrono::milliseconds{ ms } });
                    hover_visual.StartAnimation(L"Opacity", anim);
                };
                row.PointerEntered([animate_hover](winrt::Windows::Foundation::IInspectable const&,
                                                   ui::xaml::Input::PointerRoutedEventArgs const&)
                {
                    animate_hover(1.0f, 100);
                });
                row.PointerExited([animate_hover](winrt::Windows::Foundation::IInspectable const&,
                                                  ui::xaml::Input::PointerRoutedEventArgs const&)
                {
                    animate_hover(0.0f, 140);
                });
                auto act = entry.on_activate;
                row.Tapped([st, act, on_close](winrt::Windows::Foundation::IInspectable const&,
                                               ui::xaml::Input::TappedRoutedEventArgs const&)
                {
                    *st->closed = true;
                    if (on_close) { on_close(); }
                    if (act) { act(); }
                    st->dismiss();
                });
            }

            items.Children().Append(row);
        }

        overlay.Children().Append(panel);

        // ---- 打开动画定时器（weak_ptr，无环）----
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
            double t = static_cast<double>(s->elapsed_ms) / 180.0;
            if (t > 1.0) { t = 1.0; }
            double f = 1.0 - t;
            double e = 1.0 - f * f * f;   // decelerate
            if (s->panel) { s->panel.Opacity(e); }
            if (s->shift) { s->shift.Y(8.0 * (1.0 - e)); }
            if (t >= 1.0)
            {
                s->animating = false;
                timer.Stop();
            }
        });

        FluentMenu m;
        m.state_ = st;
        m.overlay_ = overlay;
        m.panel_ = panel;
        return m;
    }

    ui::ctl::Grid overlay() const { return overlay_; }

    // 把面板摆到窗口内。
    //   anchor_x / anchor_y  按钮在窗口内的左上角
    //   anchor_w / anchor_h  按钮尺寸
    //   right_align          true = 面板右边缘对齐按钮右边缘（命令栏最右的「⋯」用）
    //                        false = 面板左边缘对齐按钮左边缘
    void place_at(double anchor_x, double anchor_y,
                  double anchor_w, double anchor_h,
                  double window_w, double window_h,
                  bool right_align)
    {
        if (!panel_)
        {
            return;
        }
        double w = 240.0;
        double h = panel_.ActualHeight();
        if (h <= 0)
        {
            // 还没布局出来，按项数估一个
            h = 0;
            for (auto const& e : state_->entries)
            {
                h += e.separator ? 9.0 : 34.0;
            }
            h += 8;
        }

        // 贴着按钮下沿 4px
        double x = right_align ? (anchor_x + anchor_w - w) : anchor_x;
        double y = anchor_y + anchor_h + 4;

        // 夹在窗口内
        if (x + w > window_w - 8) { x = window_w - w - 8; }
        if (x < 8) { x = 8; }
        if (y + h > window_h - 8) { y = window_h - h - 8; }
        if (y < 8) { y = 8; }

        panel_.Margin({ x, y, 0, 0 });
        // 打开动画
        if (state_->animating) { state_->timer.Stop(); }
        if (state_->panel && state_->shift)
        {
            if (app::settings().animations)
            {
                state_->elapsed_ms = 0;
                state_->animating = true;
                state_->panel.Opacity(0.0);
                state_->shift.Y(8.0);
                state_->timer.Start();
            }
            else
            {
                state_->panel.Opacity(1.0);
                state_->shift.Y(0.0);
            }
        }
    }

    void hide() { overlay_ = nullptr; }

private:
    std::shared_ptr<State> state_;
    ui::ctl::Grid overlay_{ nullptr };
    ui::ctl::Border panel_{ nullptr };
};

}  // namespace app
