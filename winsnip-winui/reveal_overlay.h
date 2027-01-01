// reveal_overlay.h —— 悬停光效（Windows 的 "Reveal" 高光）
//
// 照 Python 版 winsnip/ui/widgets.py 的 RevealOverlay（137 行自绘）。
//
//   色标（照抄）：
//     offset 0.00  → 透明度 peak
//     offset 0.30  → peak * 0.42
//     offset 0.65  → peak * 0.10
//     offset 1.00  → 0
//   peak：深色 0.15 * strength；浅色 0.50 * strength
//   半径：min(max(w,h) * 0.34, 300)
//
// ## 为什么用 Composition 而不是 XAML 的 RadialGradientBrush
//
// 试过 XAML 的 Microsoft.UI.Xaml.Media.RadialGradientBrush：
//   · MappingMode=Absolute 设了不生效（回读还是 0），像素值被当比例解释
//   · 改成相对比例后，改 Center **不触发重绘** —— 光心停在初始的 (0.5,0.5)
// 这两条一起导致"光在固定位置不动"。
//
// Composition 的 CompositionRadialGradientBrush 是给动画设计的：
// EllipseCenter / EllipseRadius 改动立即生效，不需要重新赋 Background。
#pragma once

#include <memory>

#include <winrt/Microsoft.UI.Composition.h>
#include <winrt/Microsoft.UI.Xaml.Hosting.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>

#include "config.h"
#include "ui.h"

namespace app
{

class RevealOverlay
{
public:
    struct State
    {
        winrt::Microsoft::UI::Composition::SpriteVisual visual{ nullptr };
        winrt::Microsoft::UI::Composition::CompositionRadialGradientBrush brush{ nullptr };
        double peak = 0.0;

        // 噪点颗粒层：96×96 的噪点平铺成 600×600 贴图，用 Ellipse + ImageBrush
        // 裁成跟随鼠标的圆形光圈（WinUI 3 的 UIElement.Clip 只支持矩形）。
        // 照 Python 版 RevealOverlay：颗粒 alpha 0..8，叠加不透明度 0.6，用来消除
        // 8 位径向渐变在 300px 范围里的色带（Acrylic 的 grain 做法）。
        ui::shapes::Ellipse noise{ nullptr };
        ui::xaml::Media::TranslateTransform noiseShift{ nullptr };
    };

    // element：要挂光效的 UIElement（光效会画在它**下面一层**，
    //          用 SetElementChildVisual，不影响元素自己的背景）
    // 返回的对象只管更新状态，绘制由 Composition 负责。
    static std::wstring noise_png_path()
    {
        wchar_t exe[MAX_PATH]{};
        ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring dir(exe);
        dir = dir.substr(0, dir.find_last_of(L'\\'));
        // 打包后是 exe 旁边 assets；源码目录里从 out 往上一层
        for (auto const& p : { dir + L"\\assets\\reveal_noise.png",
                               dir + L"\\..\\assets\\reveal_noise.png" })
        {
            if (::GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES)
            {
                return p;
            }
        }
        return {};
    }

    static RevealOverlay Make(ui::ctl::Grid const& element, bool dark)
    {
        auto st = std::make_shared<State>();

        // 强度系数（照 Python 版 settings 里的 reveal_strength）
        // 系数照 Python 版 theme.reveal_strength:
        //   weak 0.55 / normal 1.0 / strong 1.65
        auto strength_of = [](std::wstring const& s) -> double
        {
            if (s == L"normal") { return 1.0; }
            if (s == L"strong") { return 1.65; }
            return 0.55;   // weak / 缺省
        };
        double strength = strength_of(settings().reveal_strength);
        st->peak = (dark ? 0.15 : 0.50) * strength;

        if (st->peak <= 0.0)
        {
            RevealOverlay r;
            r.state_ = st;
            return r;
        }

        auto compositor = winrt::Microsoft::UI::Xaml::Hosting::ElementCompositionPreview
                              ::GetElementVisual(element)
                              .Compositor();

        auto brush = compositor.CreateRadialGradientBrush();
        // 归一化坐标：0.5 = 元素中心，1.0 = 铺满整个元素
        brush.EllipseCenter({ 0.5f, 0.5f });
        brush.EllipseRadius({ 0.5f, 0.5f });

        auto stop = [&](float offset, float alpha)
        {
            auto g = compositor.CreateColorGradientStop();
            g.Offset(offset);
            g.Color(winrt::Windows::UI::Color{
                static_cast<unsigned char>(255.0f * alpha), 255, 255, 255 });
            return g;
        };
        auto stops = brush.ColorStops();
        stops.InsertAt(0, stop(0.0f, static_cast<float>(st->peak)));
        stops.InsertAt(1, stop(0.30f, static_cast<float>(st->peak * 0.42)));
        stops.InsertAt(2, stop(0.65f, static_cast<float>(st->peak * 0.10)));
        stops.InsertAt(3, stop(1.00f, 0.0f));

        auto visual = compositor.CreateSpriteVisual();
        visual.Brush(brush);
        visual.Opacity(0.0f);

        // 挂到元素的**子视觉**上 —— 会盖在元素背景之上、内容之下
        winrt::Microsoft::UI::Xaml::Hosting::ElementCompositionPreview
            ::SetElementChildVisual(element, visual);

        st->visual = visual;
        st->brush = brush;

        // ---- 噪点颗粒层 ----
        auto png = noise_png_path();
        if (!png.empty())
        {
            std::wstring uri = L"file:///" + png;
            for (auto& ch : uri)
            {
                if (ch == L'\\') { ch = L'/'; }
            }
            auto bitmap = winrt::Microsoft::UI::Xaml::Media::Imaging::BitmapImage();
            bitmap.UriSource(winrt::Windows::Foundation::Uri{ winrt::hstring(uri) });

            auto imgBrush = ui::media::ImageBrush();
            imgBrush.ImageSource(bitmap);
            imgBrush.Stretch(ui::media::Stretch::UniformToFill);

            auto ellipse = ui::shapes::Ellipse();
            ellipse.Fill(imgBrush);
            ellipse.Width(2.0);
            ellipse.Height(2.0);
            ellipse.HorizontalAlignment(ui::xaml::HorizontalAlignment::Left);
            ellipse.VerticalAlignment(ui::xaml::VerticalAlignment::Top);
            ellipse.IsHitTestVisible(false);
            ellipse.Opacity(0.0);

            auto shift = ui::xaml::Media::TranslateTransform();
            ellipse.RenderTransform(shift);
            element.Children().Append(ellipse);

            st->noise = ellipse;
            st->noiseShift = shift;
        }

        RevealOverlay r;
        r.state_ = st;
        return r;
    }

    // 鼠标移到 (x, y)（元素内像素坐标）+ 透明度 0..1
    void move_to(double x, double y, double width, double height, double reveal)
    {
        auto st = state_;
        if (!st || st->peak <= 0.0 || !st->brush)
        {
            return;
        }
        if (width <= 1.0 || height <= 1.0)
        {
            return;
        }
        double radius = (width > height ? width : height) * 0.34;
        if (radius > 300.0) { radius = 300.0; }
        if (radius <= 1.0)
        {
            return;
        }

        // Composition 用归一化坐标，且每次都重新设 —— 改属性会立即重绘
        st->brush.EllipseCenter({
            static_cast<float>(x / width),
            static_cast<float>(y / height) });
        st->brush.EllipseRadius({
            static_cast<float>(radius / width),
            static_cast<float>(radius / height) });

        // 视觉尺寸要跟上元素，否则 SpriteVisual 默认是 0×0 什么都看不到
        st->visual.Size({ static_cast<float>(width), static_cast<float>(height) });
        st->visual.Opacity(
            static_cast<float>(reveal < 0.0 ? 0.0 : (reveal > 1.0 ? 1.0 : reveal)));

        if (st->noise && st->noiseShift)
        {
            double op = (reveal < 0.0 ? 0.0 : (reveal > 1.0 ? 1.0 : reveal)) * 0.6;
            st->noise.Opacity(op);
            st->noise.Width(radius * 2.0);
            st->noise.Height(radius * 2.0);
            st->noiseShift.X(x - radius);
            st->noiseShift.Y(y - radius);
        }
    }

    void hide()
    {
        if (state_ && state_->visual)
        {
            state_->visual.Opacity(0.0f);
        }
        if (state_ && state_->noise)
        {
            state_->noise.Opacity(0.0);
        }
    }

    bool enabled() const { return state_ && state_->peak > 0.0; }
    bool noise_enabled() const { return state_ && state_->noise != nullptr; }

private:
    std::shared_ptr<State> state_;
};

}  // namespace app
