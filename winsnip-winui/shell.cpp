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
    void OnLaunched(winrt::Microsoft::UI::Xaml::LaunchActivatedEventArgs const&) try
    {
        // WinUI 3 的所有控件（NavigationView / ComboBox / ToggleSwitch…）的默认样式
        // 都来自 XamlControlsResources，不加载的话控件能建但会在若干秒后崩掉
        // （现象：窗口显示 15 秒后消失，退出码为空）。
        // WinUI 3 的所有控件（NavigationView / ComboBox / ToggleSwitch…）的默认样式
        // 都来自 XamlControlsResources。这里无条件加载一份：
        // 之前判断"已有就跳过"是错的 —— Application 默认那个不含完整模板，
        // NavigationView 会抛 0x80004005 Cannot find AcrylicBackgroundFillColorDefaultBrush。
        auto res = winrt::Microsoft::UI::Xaml::Application::Current().Resources();
        res.MergedDictionaries().Append(
            winrt::Microsoft::UI::Xaml::Controls::XamlControlsResources{});
        // 主题要在资源合并之后设，ThemeDictionaries 才会解析。
        winrt::Microsoft::UI::Xaml::Application::Current().RequestedTheme(
            winrt::Microsoft::UI::Xaml::ApplicationTheme::Dark);
        printf("[shell] resources ready\n");
        fflush(stdout);

        app::CreateMainWindow();
        printf("[shell] window created\n");
        fflush(stdout);
    }
    catch (winrt::hresult_error const& e)
    {
        printf("[shell] OnLaunched failed: 0x%08X %ls\n",
               static_cast<unsigned>(e.code()), e.message().c_str());
        fflush(stdout);
    }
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

    // WindowsAppSDK 2.7：majorMinor = 0x0002_0007
    const UINT32 majorMinor = 0x00020007;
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
