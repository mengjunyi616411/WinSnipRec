// easter_egg.h —— 彩蛋
//
// 照 Python 版 winsnip/ui/easter_egg.py（338 行）：
//   触发词    "廉丰榕"（在任意输入框里输入这几个字）
//   弹窗      360×650 卡片，显示 assets/egg/NN.jpg 里的一张图
//   然后问    「准许？」是/否
//   选「是」  再弹一个小窗「你承认啦！」
//
// 素材在仓库的 assets/egg/ 下（原版就是这些图）。C++ 版从 exe 目录的
// assets/egg/ 里找，找不到就退化成纯文字彩蛋。
#pragma once

#include <windows.h>
#include <shellapi.h>

#include <string>
#include <vector>

#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>

#include "i18n.h"
#include "popup_menu.h"
#include "title_bar.h"
#include "ui.h"
#include "window_style.h"

namespace app
{

namespace detail
{

//: 触发词
inline constexpr wchar_t const* kEggTrigger = L"廉丰榕";

// 找 assets/egg 目录
inline std::wstring egg_dir()
{
    wchar_t exe[MAX_PATH]{};
    ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe);
    dir = dir.substr(0, dir.find_last_of(L'\\'));

    // exe 目录 / .. / ../.. 都找一遍（源码目录和打包后的相对位置不同）
    std::wstring candidates[] = {
        dir + L"\\assets\\egg",
        dir + L"\\..\\assets\\egg",
        dir + L"\\..\\..\\assets\\egg",
    };
    for (auto const& c : candidates)
    {
        DWORD attr = ::GetFileAttributesW(c.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY))
        {
            return c;
        }
    }
    return {};
}

// 列出目录里的 jpg/png
inline std::vector<std::wstring> egg_pictures(std::wstring const& dir)
{
    std::vector<std::wstring> out;
    if (dir.empty())
    {
        return out;
    }
    WIN32_FIND_DATAW fd{};
    HANDLE h = ::FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
    {
        return out;
    }
    do
    {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            continue;
        }
        std::wstring name = fd.cFileName;
        size_t dot = name.find_last_of(L'.');
        if (dot == std::wstring::npos)
        {
            continue;
        }
        std::wstring ext;
        for (size_t i = dot; i < name.size(); ++i)
        {
            ext += static_cast<wchar_t>(towlower(name[i]));
        }
        if (ext == L".jpg" || ext == L".jpeg" || ext == L".png" || ext == L".webp")
        {
            out.push_back(dir + L"\\" + name);
        }
    } while (::FindNextFileW(h, &fd));
    ::FindClose(h);
    // 按文件名排序，保证每次打开都是同一张（01.jpg 起）
    for (size_t i = 0; i + 1 < out.size(); ++i)
    {
        for (size_t j = i + 1; j < out.size(); ++j)
        {
            if (out[j] < out[i])
            {
                std::swap(out[i], out[j]);
            }
        }
    }
    return out;
}

// 检查输入文字是否含触发词（照 Python 版 triggers()）
inline bool triggers(std::wstring const& text)
{
    return text.find(kEggTrigger) != std::wstring::npos;
}

}  // namespace detail

// 弹彩蛋窗口。pictures 为空时退化成文字彩蛋。
inline void show_easter_egg()
{
    auto c = appearance::colors();

    auto dir = detail::egg_dir();
    auto pictures = detail::egg_pictures(dir);
    printf("[egg] 素材目录: ");
    wprintf(L"%ls", dir.empty() ? L"(没找到)" : dir.c_str());
    printf("  图片 %zu 张\n", pictures.size());
    fflush(stdout);

    // ---- 卡片（360 宽；有图时高一点）----
    // 原版是 360×650 固定尺寸，图片按 300×470 上限缩放。
    auto root = ui::ctl::Grid();
    root.RequestedTheme(appearance::element_theme());
    root.Background(ui::Brush(c.window_bg));
    root.MinWidth(360);

    ui::ctl::RowDefinition r0;
    r0.Height(ui::xaml::GridLength{ 44, ui::xaml::GridUnitType::Pixel });
    ui::ctl::RowDefinition r1;
    r1.Height(ui::xaml::GridLength{ 1, ui::xaml::GridUnitType::Star });
    root.RowDefinitions().Append(r0);
    root.RowDefinitions().Append(r1);

    winrt::Microsoft::UI::Xaml::Window w;
    w.Title(winrt::hstring(i18n::t(L"彩蛋")));
    w.SystemBackdrop(nullptr);

    // 标题栏（这版不画 caption 按钮，用系统的）
    auto tb = MakeTitleBar(
        i18n::t(L"彩蛋"), L"\uE946", c.text_primary,
        c.control_bg_hover, appearance::caption_close_hover(),
        [&w] { if (auto aw = w.AppWindow()) { ::ShowWindow(hwnd_of(w), SW_MINIMIZE); } },
        [] {},
        [&w] { if (auto aw = w.AppWindow()) { aw.Destroy(); } },
        /*show_buttons=*/false);
    ui::ctl::Grid::SetRow(tb.root, 0);
    root.Children().Append(tb.root);

    auto body = ui::ctl::StackPanel();
    body.Spacing(16);
    body.Padding({ 20, 8, 20, 18 });
    body.HorizontalAlignment(ui::xaml::HorizontalAlignment::Stretch);

    // 图片（有素材时）
    if (!pictures.empty())
    {
        auto image = ui::ctl::Image();
        image.Stretch(ui::media::Stretch::Uniform);
        image.MaxWidth(300);
        image.MaxHeight(470);

        auto bitmap = ui::media::Imaging::BitmapImage();
        std::wstring uri = L"file:///" + pictures[0];
        for (auto& ch : uri)
        {
            if (ch == L'\\') { ch = L'/'; }
        }
        bitmap.UriSource(winrt::Windows::Foundation::Uri{ winrt::hstring(uri) });
        image.Source(bitmap);
        body.Children().Append(image);
    }
    else
    {
        // 没素材：给个占位说明
        auto note = ui::Body(i18n::t(L"（assets/egg 里没有图片，文字版彩蛋）"));
        note.Foreground(ui::Brush(c.text_secondary));
        note.TextWrapping(ui::xaml::TextWrapping::Wrap);
        body.Children().Append(note);
    }

    // 问句
    auto question = ui::Text(i18n::t(L"准许？"), 20, 700);
    question.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
    body.Children().Append(question);

    // 是 / 否
    auto btnRow = ui::ctl::StackPanel();
    btnRow.Orientation(ui::ctl::Orientation::Horizontal);
    btnRow.Spacing(12);
    btnRow.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);

    auto yesBtn = ui::MakeButton(i18n::t(L"是"), true, c.accent);
    auto noBtn = ui::MakeButton(i18n::t(L"否"));

    // 选「是」再弹一个小窗
    // 第一个窗口的引用（选「是」时要关掉它）
    auto winRef = std::make_shared<std::shared_ptr<winrt::Microsoft::UI::Xaml::Window>>();
    yesBtn.Tapped([winRef](
        winrt::Windows::Foundation::IInspectable const&,
        ui::xaml::Input::TappedRoutedEventArgs const&)
    {
        // 弹「你承认啦！」
        auto c2 = appearance::colors();
        auto root2 = ui::ctl::Grid();
        root2.RequestedTheme(appearance::element_theme());
        root2.Background(ui::Brush(c2.window_bg));

        auto text = ui::Text(i18n::t(L"你承认啦！"), 17, 700);
        text.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
        text.VerticalAlignment(ui::xaml::VerticalAlignment::Center);
        ui::ctl::Grid::SetRow(text, 0);
        root2.Children().Append(text);

        auto ok = ui::MakeButton(i18n::t(L"好"), true, c2.accent);
        ok.HorizontalAlignment(ui::xaml::HorizontalAlignment::Center);
        ok.VerticalAlignment(ui::xaml::VerticalAlignment::Bottom);
        ok.Margin({ 0, 0, 0, 20 });
        root2.Children().Append(ok);

        winrt::Microsoft::UI::Xaml::Window w2;
        w2.Title(winrt::hstring(i18n::t(L"彩蛋")));
        w2.SystemBackdrop(nullptr);
        w2.Content(root2);
        if (auto aw = w2.AppWindow())
        {
            aw.Resize({ 360, 240 });
            if (auto tb2 = aw.TitleBar())
            {
                tb2.ExtendsContentIntoTitleBar(false);
            }
        }
        // WinRT 对象的 operator new 被删了，不能 new Window。
        // 用 new shared_ptr 持有（shared_ptr 本身是普通类型）。
        auto* keep2 = new std::shared_ptr<winrt::Microsoft::UI::Xaml::Window>(
            std::make_shared<winrt::Microsoft::UI::Xaml::Window>(w2));
        ok.Tapped([keep2](
            winrt::Windows::Foundation::IInspectable const&,
            ui::xaml::Input::TappedRoutedEventArgs const&)
        {
            if (*keep2)
            {
                if (auto aw = (*keep2).get()->AppWindow()) { aw.Destroy(); }
            }
        });
        w2.Activate();

        // 关掉第一个
        if (*winRef && (*winRef)->AppWindow())
        {
            (*winRef)->AppWindow().Destroy();
        }
    });
    noBtn.Tapped([&w](
        winrt::Windows::Foundation::IInspectable const&,
        ui::xaml::Input::TappedRoutedEventArgs const&)
    {
        if (auto aw = w.AppWindow()) { aw.Destroy(); }
    });

    btnRow.Children().Append(yesBtn);
    btnRow.Children().Append(noBtn);
    body.Children().Append(btnRow);

    ui::ctl::Grid::SetRow(body, 1);
    root.Children().Append(body);

    w.Content(root);
    *winRef = std::make_shared<winrt::Microsoft::UI::Xaml::Window>(w);
    if (auto aw = w.AppWindow())
    {
        aw.Resize({ 360, 650 });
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

    static std::vector<winrt::Microsoft::UI::Xaml::Window> keep;
    keep.push_back(w);
}

}  // namespace app
