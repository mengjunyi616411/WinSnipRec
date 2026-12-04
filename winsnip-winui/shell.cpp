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

#include "config.h"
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

    ~App()
    {
        printf("[shell] !!! App DESTRUCTOR !!!\n");
        fflush(stdout);
    }

    void OnLaunched(winrt::Microsoft::UI::Xaml::LaunchActivatedEventArgs const&) try
    {
        {
            // 读到的设置打出来，方便核对和 Python 版的 settings.json 是否一致
            auto& cfg = app::settings();
            printf("[shell] settings: theme=%ls style=%ls lang=%ls fps=%d crf=%d "
                   "countdown=%d capture_cursor=%d minimize_to_tray=%d\n",
                   cfg.theme.c_str(), cfg.style.c_str(), cfg.language.c_str(),
                   cfg.fps, cfg.crf, cfg.countdown,
                   cfg.capture_cursor ? 1 : 0, cfg.minimize_to_tray ? 1 : 0);
            printf("[shell] settings: update_channel=%ls mirror=%ls\n",
                   cfg.update_channel.c_str(), cfg.update_mirror.c_str());
            printf("[shell] settings: video_dir=%ls\n", cfg.video_dir.c_str());
            printf("[shell] settings: json=%ls\n", app::settings_path().c_str());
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
    // --save-test：只做一次「读 -> 改 -> 写」然后退出，用于验证和 Python 版互通
    if (wcsstr(::GetCommandLineW(), L"--iotest") != nullptr)
    {
        // 对照实验：不同路径 / 不同 flag，找出 ACCESS_DENIED 的原因
        wchar_t tmp[MAX_PATH]{};
        ::GetTempPathW(MAX_PATH, tmp);
        std::wstring tempPath = std::wstring(tmp) + L"winsnip_iotest.json";

        struct Case { wchar_t const* label; wchar_t const* path; DWORD disp; DWORD share; };
        std::wstring realPath = app::settings_path();
        Case cases[] = {
            { L"temp/CREATE_ALWAYS/share0 ", tempPath.c_str(), CREATE_ALWAYS, 0 },
            { L"temp/CREATE_ALWAYS/shareR ", tempPath.c_str(), CREATE_ALWAYS, FILE_SHARE_READ },
            { L"real/CREATE_ALWAYS/share0 ", realPath.c_str(), CREATE_ALWAYS, 0 },
            { L"real/CREATE_ALWAYS/shareRW", realPath.c_str(), CREATE_ALWAYS, FILE_SHARE_READ | FILE_SHARE_WRITE },
            { L"real/OPEN_ALWAYS/shareRW ", realPath.c_str(), OPEN_ALWAYS, FILE_SHARE_READ | FILE_SHARE_WRITE },
        };
        for (auto const& c : cases)
        {
            HANDLE h = ::CreateFileW(c.path, GENERIC_WRITE, c.share, nullptr,
                                     c.disp, FILE_ATTRIBUTE_NORMAL, nullptr);
            printf("  %s -> %s err=%lu\n", jsonlite::narrow(c.label).c_str(),
                   h == INVALID_HANDLE_VALUE ? "FAIL" : "ok",
                   h == INVALID_HANDLE_VALUE ? ::GetLastError() : 0UL);
            if (h != INVALID_HANDLE_VALUE) { ::CloseHandle(h); }
        }
        // 再试几种 API，看是不是只有 CreateFileW 有问题
        printf("  --- 其它 API ---\n");
        {
            FILE* fp = nullptr;
            errno_t e1 = _wfopen_s(&fp, tempPath.c_str(), L"wb");
            printf("  _wfopen_s  -> %s errno=%d\n", (e1 == 0 && fp) ? "ok" : "FAIL", e1);
            if (fp) { fclose(fp); }
        }
        {
            FILE* fp = nullptr;
            errno_t e2 = _wfopen_s(&fp, realPath.c_str(), L"wb");
            printf("  _wfopen_s(real) -> %s errno=%d\n", (e2 == 0 && fp) ? "ok" : "FAIL", e2);
            if (fp) { fclose(fp); }
        }
        {
            wchar_t buf[MAX_PATH]{};
            ::GetModuleFileNameW(nullptr, buf, MAX_PATH);
            std::wstring beside = std::wstring(buf);
            auto slash = beside.find_last_of(L"\\");
            beside = beside.substr(0, slash + 1) + L"iotest_beside.txt";
            HANDLE h2 = ::CreateFileW(beside.c_str(), GENERIC_WRITE, 0, nullptr,
                                      CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            printf("  CreateFileW(exe旁边) -> %s err=%lu\n",
                   h2 == INVALID_HANDLE_VALUE ? "FAIL" : "ok",
                   h2 == INVALID_HANDLE_VALUE ? ::GetLastError() : 0UL);
            if (h2 != INVALID_HANDLE_VALUE) { ::CloseHandle(h2); ::DeleteFileW(beside.c_str()); }
        }

        ::DeleteFileW(tempPath.c_str());
        return 0;
    }

    if (wcsstr(::GetCommandLineW(), L"--save-test") != nullptr)
    {
        auto& cfg = app::settings();
        printf("[save-test] before: fps=%d theme=", cfg.fps);
        wprintf(L"%ls\n", cfg.theme.c_str());
        cfg.fps = (cfg.fps == 60) ? 30 : 60;
        cfg.theme = (cfg.theme == L"light") ? L"dark" : L"light";
        cfg.save();
        printf("[save-test] after:  fps=%d theme=", cfg.fps);
        wprintf(L"%ls\n", cfg.theme.c_str());
        printf("[save-test] written to ");
        wprintf(L"%ls\n", app::settings_path().c_str());
        return 0;
    }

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
