// shell.cpp —— WinSnipRec 的 WinUI 3 主程序入口
//
// 编译：build.bat shell.cpp
// 运行：out\shell.exe
//
// 这个文件只做三件事：
//   1. MddBootstrapInitialize —— unpackaged 应用接入 WindowsAppRuntime
//   2. init_apartment —— WinUI 需要 STA
//   3. Application::Start —— 建主窗口
//
// 界面全在 main_window.h / settings_page.h 里，用 C++ 代码构建，不用 XAML。

#include <windows.h>
#include <MddBootstrap.h>
#include <shellapi.h>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Microsoft.UI.Xaml.h>

#include "main_window.h"

#include <cstdio>

#pragma comment(linker, "/SUBSYSTEM:CONSOLE")

namespace
{
struct App : winrt::Microsoft::UI::Xaml::ApplicationT<App>
{
    App()
    {
        // WindowsAppSDK 1.8 会自己加载 XamlControlsResources，
        // 这里只设主题。注意：构造函数里不能访问 Resources() —— XAML 运行时
        // 那一刻还没建好 Application.Resources，会抛 0x8000FFFF (E_UNEXPECTED)。
        RequestedTheme(winrt::Microsoft::UI::Xaml::ApplicationTheme::Dark);

        // 挂上未处理异常事件：不挂的话进程会直接消失，退出码为空，
        // 完全看不出原因。
        UnhandledException([](auto const&, winrt::Microsoft::UI::Xaml::UnhandledExceptionEventArgs const& e)
        {
            printf("[shell] UNHANDLED 0x%08X %ls\n",
                   static_cast<unsigned>(e.Exception()), e.Message().c_str());
            fflush(stdout);
        });

        printf("[shell] App ctor ok (dark theme + handler)\n");
        fflush(stdout);
    }

    void OnLaunched(winrt::Microsoft::UI::Xaml::LaunchActivatedEventArgs const&) try
    {
        // NavigationView 的默认模板会引用 TabView 系列的画刷，
        // 而 unpackaged 的 C++ 应用里这些资源不在默认字典中，
        // 不补就会抛 0x802B000A Cannot find a Resource ... TabViewButtonBackground。
        // 这里给一套透明兜底值 —— 视觉上和 WinUI 默认几乎无差别。
        try
        {
            auto r = Resources();
            auto put = [&](winrt::hstring const& key)
            {
                if (!r.HasKey(winrt::box_value(key)))
                {
                    r.Insert(winrt::box_value(key),
                             winrt::Microsoft::UI::Xaml::Media::SolidColorBrush{
                                 winrt::Windows::UI::Colors::Transparent() });
                }
            };
            for (auto const& key : {
                L"TabViewButtonBackground",
                L"TabViewButtonBackgroundPointerOver",
                L"TabViewButtonBackgroundPressed",
                L"TabViewButtonBackgroundDisabled",
                L"TabViewButtonForeground",
                L"TabViewButtonForegroundPointerOver",
                L"TabViewButtonForegroundPressed",
                L"TabViewButtonForegroundDisabled",
                L"TabViewItemHeaderBackground",
                L"TabViewItemHeaderBackgroundSelected",
            })
            {
                put(key);
            }
            printf("[shell] resource fallbacks injected\n");
            fflush(stdout);
        }
        catch (winrt::hresult_error const& e)
        {
            printf("[shell] fallback inject failed 0x%08X\n", static_cast<unsigned>(e.code()));
            fflush(stdout);
        }

        app::CreateMainWindow();
        // 关键：窗口必须由 App 成员持有。只放全局 inline 变量时，
        // 15 秒左右 GC 会连窗口一起回收（现象：窗口自己消失，退出码为空）。
        m_window = app::LastWindow();
        printf("[shell] window created, held by App\n");
        fflush(stdout);
    }
    catch (winrt::hresult_error const& e)
    {
        printf("[shell] OnLaunched failed: 0x%08X %ls\n",
               static_cast<unsigned>(e.code()), e.message().c_str());
        fflush(stdout);
    }

    // 窗口必须由 App 成员持有：只放全局 inline 变量时，
    // 15 秒左右 GC 会把窗口一起回收（窗口自己消失，退出码为空）。
    winrt::Microsoft::UI::Xaml::Window m_window{ nullptr };
};

// App 实例必须被全局持有：winrt::make<App>() 的返回值如果丢掉，
// 引用计数归零后 GC 会回收它，连带 OnLaunched 里建的窗口一起销毁
// （现象是窗口显示十几秒后自己消失，退出码为空）。
winrt::Microsoft::UI::Xaml::Application g_app{ nullptr };

}  // namespace

int main()
{
    printf("[shell] main entered\n");
    fflush(stdout);

    // WindowsAppSDK 1.8：majorMinor = 0x0001_0008
    const UINT32 majorMinor = 0x00010008;   // WindowsAppSDK 1.8
    PACKAGE_VERSION minVersion{};
    HRESULT hr = MddBootstrapInitialize(majorMinor, L"", minVersion);
    if (FAILED(hr))
    {
        printf("[shell] MddBootstrapInitialize failed: 0x%08X\n", static_cast<unsigned>(hr));
        fflush(stdout);
        return 1;
    }
    printf("[shell] bootstrap ok\n");
    fflush(stdout);

    winrt::init_apartment(winrt::apartment_type::single_threaded);

    printf("[shell] apartment ok\n");
    fflush(stdout);

    winrt::Microsoft::UI::Xaml::Application::Start([](auto&&)
    {
        g_app = winrt::make<App>().as<winrt::Microsoft::UI::Xaml::Application>();
    });

    printf("[shell] Application::Start returned\n");
    fflush(stdout);

    MddBootstrapShutdown();
    return 0;
}
