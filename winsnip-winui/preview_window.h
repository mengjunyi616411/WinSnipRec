// preview_window.h —— 截图预览窗口
//
// 照 Python 版 winsnip/ui/preview.py 的 ImagePreviewWindow（189 行）：
//   720×520 卡片，最小 480×360
//   标题「截图工具」
//   中间画布：深色底 #1C1C1C，图片居中等比缩放，四周留 18px
//   底部按钮：复制 / 另存为 / 在文件夹中显示
//
// 因为是独立的 WinUI Window（不是 Page），主界面截图完可以直接弹出来。
#pragma once

#include <windows.h>
#include <shellapi.h>

#include <string>
#include <vector>

#include "capture.h"
#include "popup_menu.h"
#include "title_bar.h"
#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>

#include "ui.h"
#include "window_style.h"

namespace app
{

// 显示预览窗口。path 是刚存好的 PNG 绝对路径。
inline void show_preview_window(std::wstring const& path,
                                winrt::Microsoft::UI::Xaml::Window const& owner = nullptr)
{
    auto c = appearance::colors();

    auto root = ui::ctl::Grid();
    root.RequestedTheme(appearance::element_theme());
    root.Background(ui::Brush(c.window_bg));

    ui::ctl::RowDefinition r0;
    r0.Height(ui::xaml::GridLength{ 44, ui::xaml::GridUnitType::Pixel });
    ui::ctl::RowDefinition r1;
    r1.Height(ui::xaml::GridLength{ 1, ui::xaml::GridUnitType::Star });
    ui::ctl::RowDefinition r2;
    r2.Height(ui::xaml::GridLength{ 52, ui::xaml::GridUnitType::Pixel });
    root.RowDefinitions().Append(r0);
    root.RowDefinitions().Append(r1);
    root.RowDefinitions().Append(r2);

    winrt::Microsoft::UI::Xaml::Window w;
    w.Title(L"截图工具");

    // ---- 标题栏 ----
    auto close_hover = appearance::caption_close_hover();
    auto tb = MakeTitleBar(
        L"截图工具", L"\uE722", c.text_primary,
        c.control_bg_hover, close_hover,
        [&w] { if (auto aw = w.AppWindow()) { ::ShowWindow(hwnd_of(w), SW_MINIMIZE); } },
        [] {},
        [&w] { if (auto aw = w.AppWindow()) { aw.Destroy(); } },
        /*show_buttons=*/false);
    ui::ctl::Grid::SetRow(tb.root, 0);
    root.Children().Append(tb.root);

    // ---- 画布 ----
    // Image 控件铺满，Stretch=Uniform 就是等比缩放居中（对应 Python 版
    // ImageCanvas 里 KeepAspectRatio + 居中的行为）。四周 18px 用 Padding 实现。
    auto canvas = ui::ctl::Border();
    canvas.Background(ui::Brush(appearance::is_dark()
                                    ? ui::theme::rgb(0x1C, 0x1C, 0x1C)
                                    : ui::theme::rgb(0xF0, 0xF0, 0xF0)));
    canvas.Padding({ 18, 18, 18, 18 });

    auto image = ui::ctl::Image();
    image.Stretch(ui::media::Stretch::Uniform);
    image.HorizontalAlignment(ui::xaml::HorizontalAlignment::Stretch);
    image.VerticalAlignment(ui::xaml::VerticalAlignment::Stretch);

    // 从本地文件加载（unpackaged 用 file:// 前缀）
    auto bitmap = ui::media::Imaging::BitmapImage();
    {
        // 把反斜杠换成斜杠，中文和空格交给 Uri 处理
        std::wstring uri = L"file:///" + path;
        for (auto& ch : uri)
        {
            if (ch == L'\\') { ch = L'/'; }
        }
        bitmap.UriSource(winrt::Windows::Foundation::Uri{ winrt::hstring(uri) });
    }
    image.Source(bitmap);
    canvas.Child(image);

    ui::ctl::Grid::SetRow(canvas, 1);
    root.Children().Append(canvas);

    // ---- 底部按钮 ----
    auto bar = ui::ctl::StackPanel();
    bar.Orientation(ui::ctl::Orientation::Horizontal);
    bar.Spacing(8);
    bar.Padding({ 16, 0, 16, 0 });
    bar.VerticalAlignment(ui::xaml::VerticalAlignment::Center);

    // 复制
    auto copyBtn = ui::MakeButton(L"复制", true, c.accent);
    copyBtn.Tapped([path](
        winrt::Windows::Foundation::IInspectable const&,
        ui::xaml::Input::TappedRoutedEventArgs const&)
    {
        // GDI+ 读 PNG -> HBITMAP -> 剪贴板
        HBITMAP bmp = cap::load_png_as_bitmap(path);
        if (bmp)
        {
            cap::copy_to_clipboard(bmp);
            ::DeleteObject(bmp);
            printf("[preview] 已复制到剪贴板\n");
            fflush(stdout);
        }
        else
        {
            printf("[preview] 加载 PNG 失败\n");
            fflush(stdout);
        }
    });
    bar.Children().Append(copyBtn);

    // 另存为
    auto saveBtn = ui::MakeButton(L"另存为…");
    saveBtn.Tapped([path](
        winrt::Windows::Foundation::IInspectable const&,
        ui::xaml::Input::TappedRoutedEventArgs const&)
    {
        // 用系统的另存为对话框（GetSaveFileNameW）
        wchar_t out[MAX_PATH]{};
        wcscpy_s(out, MAX_PATH, path.c_str());
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.lpstrFile = out;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrFilter = L"PNG 图片\0*.png\0所有文件\0*.*\0";
        ofn.lpstrDefExt = L"png";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (::GetSaveFileNameW(&ofn))
        {
            ::CopyFileW(path.c_str(), out, FALSE);
            printf("[preview] 另存为成功\n");
            fflush(stdout);
        }
    });
    bar.Children().Append(saveBtn);

    // 在文件夹中显示
    auto revealBtn = ui::MakeButton(L"在文件夹中显示");
    revealBtn.Tapped([path](
        winrt::Windows::Foundation::IInspectable const&,
        ui::xaml::Input::TappedRoutedEventArgs const&)
    {
        ::ShellExecuteW(nullptr, L"open", L"explorer.exe",
                        (L"/select,\"" + path + L"\"").c_str(),
                        nullptr, SW_SHOWNORMAL);
    });
    bar.Children().Append(revealBtn);

    ui::ctl::Grid::SetRow(bar, 2);
    root.Children().Append(bar);

    // ---- 窗口 ----
    w.SystemBackdrop(nullptr);
    w.Content(root);

    if (auto aw = w.AppWindow())
    {
        aw.Resize({ 720, 520 });

        // 关掉 Mica（SystemBackdrop(nullptr) 实测不生效，要走 DWM）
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

    // 保持引用，否则窗口建完就被回收
    static std::vector<winrt::Microsoft::UI::Xaml::Window> keep;
    keep.push_back(w);
}

}  // namespace app
