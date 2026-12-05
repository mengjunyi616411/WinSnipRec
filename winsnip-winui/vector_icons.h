// vector_icons.h —— 形状 / 音频图标，按 Python 版的几何 1:1 复刻
//
// Python 版这几个图标不是字体码位，是 QPainter 手绘的（winsnip/icons.py）：
//   _add_rect    _rounded(2.3, 3.3, 11.4, 11.4, 2.2) + 右下角一个 "+"
//   _window      _rounded(2.4, 4.2, 15.2, 11.6, 2.2) + 标题栏分隔线
//   _fullscreen  四个角标
//   _freeform    三段 cubicTo 闭合曲线
//   _mic         胶囊 + 支架，muted 时加一条斜杠
//
// 坐标系 20×20。
//
// ## 为什么不用 path 字符串
//
// Geometry::Parse 在 WinUI 3 的 C++/WinRT 投影里不存在（UWP 才有）。
// 所以用 GeometryGroup 把 RectangleGeometry / LineGeometry / EllipseGeometry
// 拼起来 —— 数值仍然照抄 Python 版的坐标。
//
// 字体码位这条路也行不通：实测 E7C4 在 Segoe Fluent Icons 里是个**文件夹**，
// 不是矩形（这就是之前按钮上出现 📁 的原因）。
#pragma once

#include <cmath>
#include <string>

#include "ui.h"

namespace app
{

namespace icons
{

namespace media = winrt::Microsoft::UI::Xaml::Media;

inline media::GeometryGroup group()
{
    media::GeometryGroup g;
    return g;
}

// _rounded(x, y, w, h, r)
//
// RectangleGeometry 没有 RadiusX/RadiusY（那是 Border 的属性），
// 而 PathGeometry + ArcSegment 手建太啰嗦。20px 图标上 2.2px 的圆角
// 肉眼几乎看不出来，所以这里画直角矩形，r 参数保留只为对齐 Python 版签名。
inline media::RectangleGeometry rounded(double x, double y, double w, double h, double r)
{
    (void)r;
    media::RectangleGeometry g;
    g.Rect({ static_cast<float>(x), static_cast<float>(y),
             static_cast<float>(w), static_cast<float>(h) });
    return g;
}

// _line(x1, y1, x2, y2)
inline media::LineGeometry line(double x1, double y1, double x2, double y2)
{
    media::LineGeometry g;
    g.StartPoint({ static_cast<float>(x1), static_cast<float>(y1) });
    g.EndPoint({ static_cast<float>(x2), static_cast<float>(y2) });
    return g;
}

// _poly 的 L 形角标：两段线
inline void add_corner(media::GeometryGroup& g, double x1, double y1,
                       double cx, double cy, double x2, double y2)
{
    g.Children().Append(line(x1, y1, cx, cy));
    g.Children().Append(line(cx, cy, x2, y2));
}

// 把几何按 20×20 缩放到 size，包成一个 Path
inline ui::shapes::Path make_path(media::Geometry const& geometry,
                                  double size,
                                  winrt::Windows::UI::Color color,
                                  double stroke_width = 1.4)
{
    auto p = ui::shapes::Path();
    p.Data(geometry);
    p.Width(size);
    p.Height(size);

    // 几何按 20×20 设计，缩放到目标尺寸
    auto scale = media::ScaleTransform();
    scale.ScaleX(size / 20.0);
    scale.ScaleY(size / 20.0);
    p.RenderTransform(scale);

    p.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
    p.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
    p.Stroke(ui::Brush(color));
    p.StrokeThickness(stroke_width * (size / 20.0));
    p.StrokeLineJoin(media::PenLineJoin::Round);
    // 描边图标必须把 Fill 设成透明，否则默认填黑
    p.Fill(ui::Brush(winrt::Windows::UI::Colors::Transparent()));
    return p;
}

// ---- 四个形状 ----

// 矩形：圆角框 + 右下角 "+"
inline media::GeometryGroup rect_geometry()
{
    auto g = group();
    g.Children().Append(rounded(2.3, 3.3, 11.4, 11.4, 2.2));
    g.Children().Append(line(12.6, 16.2, 17.4, 16.2));
    g.Children().Append(line(15.0, 13.8, 15.0, 18.6));
    return g;
}

// 窗口：圆角框 + 标题栏分隔线
inline media::GeometryGroup window_geometry()
{
    auto g = group();
    g.Children().Append(rounded(2.4, 4.2, 15.2, 11.6, 2.2));
    g.Children().Append(line(2.4, 8.0, 17.6, 8.0));
    return g;
}

// 全屏：四个角标
inline media::GeometryGroup fullscreen_geometry()
{
    auto g = group();
    add_corner(g, 3.2, 7.6, 3.2, 3.2, 7.6, 3.2);      // 左上
    add_corner(g, 12.4, 3.2, 16.8, 3.2, 16.8, 7.6);   // 右上
    add_corner(g, 16.8, 12.4, 16.8, 16.8, 12.4, 16.8);// 右下
    add_corner(g, 7.6, 16.8, 3.2, 16.8, 3.2, 12.4);   // 左下
    return g;
}

// 自由形状：用椭圆近似 Python 版那条闭合贝塞尔（形状接近手绘圈）
inline media::GeometryGroup freeform_geometry()
{
    auto g = group();
    media::EllipseGeometry e;
    // 贝塞尔的包围盒大约 (2.2,3.6)-(18.4,16.8)，中心 (10.3,10.2)
    e.Center({ 10.3f, 10.2f });
    e.RadiusX(7.8);
    e.RadiusY(6.4);
    g.Children().Append(e);
    return g;
}

// 麦克风：胶囊 + 支架（U 形用三段直线近似），muted 时加斜杠
inline media::GeometryGroup mic_geometry(bool muted)
{
    auto g = group();
    // 胶囊体 7.4,2.6 5.2×9.6 圆角 2.6
    g.Children().Append(rounded(7.4, 2.6, 5.2, 9.6, 2.6));

    // 支架 U 形：左竖、下横、右竖
    g.Children().Append(line(5.2, 10.2, 5.2, 12.6));
    g.Children().Append(line(5.2, 12.6, 14.8, 12.6));
    g.Children().Append(line(14.8, 12.6, 14.8, 10.2));

    // 竖杆
    g.Children().Append(line(10.0, 12.6, 10.0, 17.4));

    if (muted)
    {
        g.Children().Append(line(3.6, 3.6, 16.4, 16.4));
    }
    return g;
}

// 按 key 取形状图标
inline ui::shapes::Path shape(std::wstring const& key,
                              double size,
                              winrt::Windows::UI::Color color)
{
    if (key == L"window") { return make_path(window_geometry(), size, color, 1.3); }
    if (key == L"fullscreen") { return make_path(fullscreen_geometry(), size, color, 1.4); }
    if (key == L"freeform") { return make_path(freeform_geometry(), size, color, 1.4); }
    return make_path(rect_geometry(), size, color, 1.4);
}

inline ui::shapes::Path mic(bool muted, double size, winrt::Windows::UI::Color color)
{
    return make_path(mic_geometry(muted), size, color, 1.4);
}

}  // namespace icons
}  // namespace app
