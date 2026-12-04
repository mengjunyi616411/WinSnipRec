// capture_page.h —— 「截图」页
//
// 流程：点「新建截图」→ 全屏框选 → 抓那块 → 存 PNG 到 image_dir
//      → 按配置决定是否打开文件夹 / 复制到剪贴板
//
// 框选层在 region_picker.h，抓屏与存盘在 capture.h。
#pragma once

#include <windows.h>
#include <shellapi.h>

#include <string>

#include "capture.h"
#include "config.h"
#include "region_picker.h"
#include "ui.h"

namespace app
{

namespace detail
{

// 把刚存好的文件在资源管理器里定位
inline void reveal_file(std::wstring const& path)
{
    ::ShellExecuteW(nullptr, L"open", L"explorer.exe",
                    (L"/select,\"" + path + L"\"").c_str(),
                    nullptr, SW_SHOWNORMAL);
}

}  // namespace detail

// 一次完整的截图。返回 false 表示用户取消了。
inline bool do_capture_once(std::wstring* out_path = nullptr)
{
    cap::Rect region;
    if (!pick_region(region))
    {
        return false;
    }

    auto& cfg = settings();
    auto path = cap::join(cfg.image_dir, cap::default_filename());

    if (!cap::grab_to_png(region, path))
    {
        return false;
    }

    if (out_path)
    {
        *out_path = path;
    }
    if (cfg.open_folder_when_done)
    {
        detail::reveal_file(path);
    }
    return true;
}

inline ui::ctl::StackPanel MakeCapturePage()
{
    auto& cfg = settings();
    auto c = ui::theme::dark();
    auto fg1 = ui::Brush(c.text_primary);
    auto fg2 = ui::Brush(c.text_secondary);
    auto accent = ui::Brush(c.accent);

    auto sp = ui::ctl::StackPanel();
    sp.Padding({ ui::theme::space_32, ui::theme::space_32,
                 ui::theme::space_32, ui::theme::space_32 });
    sp.Spacing(ui::theme::space_12);

    auto title = ui::Title(L"截图");
    title.Foreground(fg1);
    sp.Children().Append(title);

    auto desc = ui::Body(L"框选屏幕区域，保存为 PNG 到「图片目录」。");
    desc.Foreground(fg2);
    sp.Children().Append(desc);

    // 状态行：最近一次截图的结果
    auto status = ui::Caption(L"准备好后点击下面的按钮开始框选");
    status.Foreground(fg2);
    status.Margin({ 0, ui::theme::space_8, 0, ui::theme::space_16 });

    // 主按钮
    auto startBtn = ui::MakeButton(L"新建截图", true, c.accent);
    startBtn.Margin({ 0, ui::theme::space_8, 0, 0 });
    startBtn.Tapped([status, fg2](
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::Input::TappedRoutedEventArgs const&)
    {
        std::wstring path;
        if (do_capture_once(&path))
        {
            status.Text(L"已保存：" + path);
        }
        else
        {
            status.Text(L"已取消");
        }
        status.Foreground(fg2);
    });

    auto btnRow = ui::ctl::StackPanel();
    btnRow.Orientation(ui::ctl::Orientation::Horizontal);
    btnRow.Spacing(ui::theme::space_8);
    btnRow.Children().Append(startBtn);

    // 打开图片目录
    auto openBtn = ui::MakeButton(L"打开图片目录");
    openBtn.Tapped([](
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::Input::TappedRoutedEventArgs const&)
    {
        ::ShellExecuteW(nullptr, L"open", settings().image_dir.c_str(),
                        nullptr, nullptr, SW_SHOWNORMAL);
    });
    btnRow.Children().Append(openBtn);

    sp.Children().Append(btnRow);
    sp.Children().Append(status);

    // 说明区
    auto hintBox = ui::ctl::StackPanel();
    hintBox.Spacing(ui::theme::space_4);
    hintBox.Margin({ 0, ui::theme::space_24, 0, 0 });

    auto hintTitle = ui::BodyStrong(L"操作说明");
    hintTitle.Foreground(fg1);
    hintBox.Children().Append(hintTitle);

    for (auto const& line : {
             L"· 鼠标拖拽选择区域，松手立即截图",
             L"· 按 Esc 或点右键取消",
             L"· 文件保存到设置里指定的「图片目录」",
             L"· 保存位置：" })
    {
        auto t = ui::Caption(line);
        t.Foreground(fg2);
        hintBox.Children().Append(t);
    }
    auto dirLine = ui::Caption(cfg.image_dir);
    dirLine.Foreground(accent);
    hintBox.Children().Append(dirLine);

    sp.Children().Append(hintBox);
    return sp;
}

}  // namespace app
