// app.cpp —— 最小可跑的 WinUI 3 窗口，纯 C++/WinRT，不用 XAML、不用 MSBuild。
//
// 编译（环境变量由 build.bat 设置）：
//   cl /nologo /std:c++20 /EHsc /W4 app.cpp /Fe:app.exe /link ^
//      Microsoft.WindowsAppRuntime.Bootstrap.lib WindowsApp.lib ^
//      /NODEFAULTLIB:OLDNAMES
//
// 运行前需要 WindowsAppRuntime 的 dll 在 PATH 或 exe 同目录。

#include <windows.h>
#include <MddBootstrap.h>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.h>
#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>

#include <cstdio>
#include <cstdarg>


#include <string>

using namespace winrt;

namespace ui = winrt::Microsoft::UI::Xaml;
namespace ctl = winrt::Microsoft::UI::Xaml::Controls;
namespace wind = winrt::Microsoft::UI::Windowing;

// 最小的 Application 子类：只负责在启动时建一个窗口。
struct App : ui::ApplicationT<App>
{
    ui::Window window{ nullptr };

    void OnLaunched(ui::LaunchActivatedEventArgs const&) try
    {
        window = ui::Window();
        window.Title(L"WinSnipRec (C++/WinRT + WinUI 3)");

        // 用代码搭界面，完全不需要 XAML。
        ctl::StackPanel panel;
        panel.Spacing(8);
        panel.Padding(ui::Thickness{ 24, 24, 24, 24 });

        ctl::TextBlock title;
        title.Text(L"WinUI 3 已跑起来");
        title.FontSize(28);
        title.FontWeight(winrt::Windows::UI::Text::FontWeight{ 600 });

        ctl::TextBlock subtitle;
        subtitle.Text(L"这个窗口是纯 C++/WinRT 建的，没有 XAML、没有 MSBuild。");
        subtitle.FontSize(14);

        ctl::Button button;
        button.Content(winrt::box_value(L"点我"));
        button.Tapped([subtitle](winrt::Windows::Foundation::IInspectable const&,
                                 winrt::Microsoft::UI::Xaml::Input::TappedRoutedEventArgs const&) mutable {
            subtitle.Text(L"按钮回调也通了。");
        });

        panel.Children().Append(title);
        panel.Children().Append(subtitle);
        panel.Children().Append(button);

        window.Content(panel);

        // 窗口尺寸 900x600，居中。
        if (auto appwin = window.AppWindow())
        {
            appwin.Resize({ 900, 600 });
        }
        window.Activate();

        printf("[app] window activated\n"); fflush(stdout);
    }
    catch (hresult_error const& e)
    {
        printf("[app] OnLaunched failed: 0x%08X %ls\n",
               static_cast<unsigned>(e.code()), e.message().c_str());
        fflush(stdout);
    }
};

#pragma comment(linker, "/SUBSYSTEM:CONSOLE")
int main()
{
    printf("[app] main entered\n"); fflush(stdout);
    // WinUI 3 需要 WindowsAppRuntime 先初始化（unpackaged 应用）。
    const UINT32 majorMinor = 0x00020007;   // WindowsAppSDK 2.7
    PACKAGE_VERSION minVersion{};
    HRESULT hr = MddBootstrapInitialize(majorMinor, L"", minVersion);
    if (FAILED(hr))
    {
        printf("[app] MddBootstrapInitialize failed: 0x%08X\n", static_cast<unsigned>(hr)); fflush(stdout);
        return 1;
    }
    printf("[app] bootstrap ok\n"); fflush(stdout);

    winrt::init_apartment(winrt::apartment_type::single_threaded);

    printf("[app] apartment ok, starting Application\n"); fflush(stdout);
    ui::Application::Start([](auto&&)
    {
        winrt::make<App>();
    });

    printf("[app] Application::Start returned\n"); fflush(stdout);
    MddBootstrapShutdown();
    return 0;
}
