// reveal_overlay.h —— 悬停光效（Windows 10/11 的 "Reveal" 高光）
//
// 照 Python 版 winsnip/ui/widgets.py 的 RevealOverlay（137 行自绘）：
//
//   一层覆盖整个窗口的径向渐变，光心跟着鼠标走。
//
//   色标（照抄）：
//     offset 0.00  → 透明度 peak
//     offset 0.30  → peak * 0.42
//     offset 0.65  → peak * 0.10
//     offset 1.00  → 0
//
//   peak：
//     深色主题  0.15 * strength   （光源在白底上没有余量，只能给一点点）
//     浅色主题  0.50 * strength   （浅色卡片 #F3F3F3 只有 12 级余量，给强了会像污渍）
//
//   半径：min(max(w,h) * 0.34, 300)
//
// Python 版用 QRadialGradient + QPainterPath 裁圆角 + 叠一层噪点纹理
// （噪点是为了破 8bit 径向渐变的色带）。这里用 XAML 的 RadialGradientBrush，
// 只需要设 Center / RadiusX / RadiusY 和几个 GradientStop。
//
// 噪点那层没做 —— 它要一张 tiled pixmap，XAML 里得用 ImageBrush + 图片资源。
// 实测色带在 300px 半径下不算明显，先留着这个差异。
#pragma once

#include <cmath>
#include <memory>

#include "config.h"
#include "ui.h"

namespace app
{

class RevealOverlay
{
public:
    struct State
    {
        ui::ctl::Border root{ nullptr };
        ui::xaml::Media::RadialGradientBrush brush{ nullptr };
        double peak = 0.0;
        double radius = 300.0;
        bool dark = true;
    };

    // dark：当前是不是深色主题
    static RevealOverlay Make(bool dark)
    {
        auto st = std::make_shared<State>();
        st->dark = dark;

        // 强度系数（照 Python 版 settings 里的 reveal_strength）
        auto strength_of = [](std::wstring const& s) -> double
        {
            if (s == L"off") { return 0.0; }
            if (s == L"strong") { return 1.6; }
            return 1.0;   // weak / 缺省
        };
        double strength = strength_of(settings().reveal_strength);
        st->peak = (dark ? 0.15 : 0.50) * strength;

        auto brush = ui::xaml::Media::RadialGradientBrush();
        // 用默认的 RelativeToBoundingBox：Center / Radius 都填 0..1 的比例。
        // 原本想用 MappingMode=Absolute 填像素坐标，但实测设了不生效
        // （回读 MappingMode 还是 0），Center 被当比例解释，光心直接飞了。
        brush.Center({ 0.5, 0.5 });
        brush.RadiusX(0.5);
        brush.RadiusY(0.5);

        // 色标：和 Python 版逐项对应
        auto s0 = ui::xaml::Media::GradientStop();
        s0.Offset(0.0);
        s0.Color(winrt::Windows::UI::Color{
            static_cast<unsigned char>(255 * st->peak), 255, 255, 255 });
        brush.GradientStops().Append(s0);

        auto s1 = ui::xaml::Media::GradientStop();
        s1.Offset(0.30);
        s1.Color(winrt::Windows::UI::Color{
            static_cast<unsigned char>(255 * st->peak * 0.42), 255, 255, 255 });
        brush.GradientStops().Append(s1);

        auto s2 = ui::xaml::Media::GradientStop();
        s2.Offset(0.65);
        s2.Color(winrt::Windows::UI::Color{
            static_cast<unsigned char>(255 * st->peak * 0.10), 255, 255, 255 });
        brush.GradientStops().Append(s2);

        auto s3 = ui::xaml::Media::GradientStop();
        s3.Offset(1.0);
        s3.Color(winrt::Windows::UI::Color{ 0, 255, 255, 255 });
        brush.GradientStops().Append(s3);

        auto border = ui::ctl::Border();
        border.Background(brush);
        // 纯装饰：不吃鼠标事件、不参与命中测试
        border.IsHitTestVisible(false);
        border.Opacity(0.0);
        st->root = border;
        st->brush = brush;

        RevealOverlay r;
        r.root_ = border;
        r.state_ = st;
        return r;
    }

    ui::ctl::Border root() const { return root_; }

    // 鼠标移到 (x, y)（控件内坐标）+ 当前透明度 0..1
    void move_to(double x, double y, double width, double height, double reveal)
    {
        auto st = state_;
        if (!st || st->peak <= 0.0)
        {
            return;
        }
        double radius = (width > height ? width : height) * 0.34;
        if (radius > 300.0) { radius = 300.0; }
        if (radius <= 1.0)
        {
            return;
        }
        // RelativeToBoundingBox：所有值都是相对元素尺寸的比例
        double w = (width > 1.0) ? width : 1.0;
        double h = (height > 1.0) ? height : 1.0;
        st->brush.Center({ static_cast<float>(x / w), static_cast<float>(y / h) });
        st->brush.RadiusX(static_cast<float>(radius / w));
        st->brush.RadiusY(static_cast<float>(radius / h));
        st->root.Opacity(reveal < 0.0 ? 0.0 : (reveal > 1.0 ? 1.0 : reveal));
    }

    // 鼠标离开
    void hide()
    {
        if (root_)
        {
            root_.Opacity(0.0);
        }
    }

    // 是否启用（off 时整层不工作）
    bool enabled() const { return state_ && state_->peak > 0.0; }

private:
    ui::ctl::Border root_{ nullptr };
    std::shared_ptr<State> state_;
};

}  // namespace app
