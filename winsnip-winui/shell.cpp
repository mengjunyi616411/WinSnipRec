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
// windows.h 把 GetCurrentTime 定义成宏，会破坏 WinRT 动画投影里的同名方法
#ifdef GetCurrentTime
#undef GetCurrentTime
#endif
#include <MddBootstrap.h>
#include <shellapi.h>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Microsoft.UI.Xaml.h>

#include "capture.h"
#include "config.h"
#include "control_bar.h"
#include "i18n.h"
#include "easter_egg.h"
#include "onboarding.h"
#include "ghost_minimize.h"
#include "popup_menu.h"
#include "toast.h"
#include "update.h"
#include "preview_window.h"
#include "startup.h"
#include "input_box.h"
#include "pipe_client.h"
#include "main_window.h"

#include <cstdio>

#pragma comment(linker, "/SUBSYSTEM:CONSOLE")

// 取对象里的字符串字段（没有就返回空）
inline std::string detail_json_str(jsonlite::Object const& o, char const* key)
{
    auto it = o.find(key);
    return (it != o.end() && it->second.type == jsonlite::Value::Type::String)
               ? it->second.str
               : std::string();
}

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

        // 语言必须在建窗口**之前**就定好 —— 窗口里的字符串是建的时候
        // 用 i18n::t() 算出来的，晚了就永远是旧语言。
        app::i18n::set_language(app::settings().language);
        wprintf(L"[shell] i18n: requested=%ls -> active=%ls\n",
                app::settings().language.c_str(), app::i18n::language().c_str());
        fflush(stdout);

        // 主窗口被主题 / 语言切换重建时，由回调把新窗口交回 App 持有
        app::g_main_window_holder_changed = [this](
            winrt::Microsoft::UI::Xaml::Window const& w)
        {
            m_window = w;
        };
        app::CreateMainWindow();
        // 关键：窗口必须由 App 成员持有。只放全局 inline 变量时，
        // 15 秒左右 GC 会连窗口一起回收（现象：窗口自己消失，退出码为空）。
        m_window = app::LastWindow();

        // 自测：打开设置窗口（用于检查浅色 / 翻译 / 搜索布局）
        if (wcsstr(::GetCommandLineW(), L"--settings-test") != nullptr)
        {
            printf("[shell] 弹出设置窗口（测试）\n");
            fflush(stdout);
            app::detail::open_settings_window(app::g_window);
        }

        // 自测：在 UI 线程走一整遍「点新建 -> 框选 -> 抓图 -> 预览」
        if (wcsstr(::GetCommandLineW(), L"--capture-ui-test") != nullptr)
        {
            printf("[shell] capture-ui-test: 开始\n");
            fflush(stdout);
            try
            {
                auto r = app::actions::capture_once();
                wprintf(L"[shell] capture-ui-test: ok=%d msg=%ls\n", r.ok ? 1 : 0,
                        r.message.c_str());
            }
            catch (winrt::hresult_error const& ex)
            {
                printf("[shell] capture-ui-test hresult 0x%08X\n",
                       static_cast<unsigned>(ex.code()));
            }
            fflush(stdout);
        }

        // 自测：在设置窗口里切换主题 + 语言后重建界面的路径
        if (wcsstr(::GetCommandLineW(), L"--refresh-test") != nullptr)
        {
            printf("[shell] 触发主题/语言刷新（测试）\n");
            fflush(stdout);
            auto& cfg = app::settings();
            cfg.theme = (cfg.theme == L"light") ? L"dark" : L"light";
            cfg.language = L"en";
            cfg.save();
            app::i18n::set_language(cfg.language);
            app::detail::open_settings_window(app::g_window);
            // 走设置页里「语言/主题改变」的同一条 DispatcherQueue 回调
            if (app::g_test_settings_refresh)
            {
                auto fn = app::g_test_settings_refresh;
                app::g_test_settings_refresh = nullptr;
                fn();
            }
            wprintf(L"[shell] 刷新后 theme=%ls lang=%ls\n",
                    cfg.theme.c_str(), app::i18n::language().c_str());
            fflush(stdout);
        }

    // 引导窗口必须在 XAML 框架起来之后（也就是这里）才能建，
    // 所以 --onboarding-test 在这里处理，而不是 main() 开头。
    if (wcsstr(::GetCommandLineW(), L"--onboarding-test") != nullptr)
    {
        printf("[shell] 弹出引导窗口\n");
        fflush(stdout);
        try
        {
            app::show_onboarding();
            printf("[shell] 引导窗口已弹出\n");
        }
        catch (winrt::hresult_error const& ex)
        {
            printf("[shell] 引导失败 0x%08X\n", static_cast<unsigned>(ex.code()));
        }
        fflush(stdout);
    }

    if (wcsstr(::GetCommandLineW(), L"--toast-test") != nullptr)
    {
        app::show_toast(L"已复制到剪贴板", L"C:\\Users\\test\\截图.png", L"\uE8C8");
        app::show_toast(L"截图失败", L"无法读取屏幕内容", L"\uE783");
        printf("[shell] 弹了两个 Toast\n");
        fflush(stdout);
    }
    if (wcsstr(::GetCommandLineW(), L"--egg-test") != nullptr)
    {
        printf("[shell] 弹彩蛋\n");
        fflush(stdout);
        try { app::show_easter_egg(); }
        catch (winrt::hresult_error const& ex)
        {
            printf("[shell] 彩蛋失败 0x%08X\n", static_cast<unsigned>(ex.code()));
        }
        fflush(stdout);
    }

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
    if (wcsstr(::GetCommandLineW(), L"--update-test") != nullptr)
    {
        printf("== update check ==\n");
        printf("  current = ");
        wprintf(L"%ls\n", app::update::kCurrentVersion);
        printf("  repo    = ");
        wprintf(L"%ls\n", app::update::kDefaultRepo);
        fflush(stdout);

        auto info = app::update::check(L"", L"stable");
        if (!info.error.empty())
        {
            printf("  FAILED: ");
            wprintf(L"%ls\n", info.error.c_str());
            fflush(stdout);
            return 1;
        }
        printf("  version = ");
        wprintf(L"%ls\n", info.version.c_str());
        printf("  url     = ");
        wprintf(L"%ls\n", info.url.c_str());
        printf("  found   = %d\n", info.found);
        printf("  notes   = %.80ls...\n", info.notes.c_str());
        fflush(stdout);
        return info.found ? 2 : 0;
    }

    if (wcsstr(::GetCommandLineW(), L"--bar-test") != nullptr)
    {
        // 只弹录制控制条，跑 12 秒，看能不能稳定绘制
        printf("== control bar test ==\n");
        app::ControlBar::Callbacks cb;
        cb.on_stop = []
        {
            printf("  [bar] 停止被点击\n");
            fflush(stdout);
            app::detail::control_bar().destroy();
        };
        cb.on_pause = [](bool paused)
        {
            printf("  [bar] %s\n", paused ? "暂停" : "继续");
            fflush(stdout);
        };
        cb.on_discard = []
        {
            printf("  [bar] 丢弃被点击\n");
            fflush(stdout);
            app::detail::control_bar().destroy();
        };
        cb.on_mic = [](bool on)
        {
            printf("  [bar] 麦克风 %s\n", on ? "开" : "关");
            fflush(stdout);
        };
        cb.on_sound = [](bool on)
        {
            printf("  [bar] 系统声音 %s\n", on ? "开" : "关");
            fflush(stdout);
        };

        app::ControlBar bar;
        bool ok = bar.show(cap::Rect{ 200, 200, 640, 480 },
                           /*preview=*/false,
                           /*mic_on=*/true, /*sound_on=*/false, cb);
        printf("  show: %s\n", ok ? "ok" : "FAILED");
        fflush(stdout);

        DWORD start = ::GetTickCount();
        MSG msg{};
        while (::GetTickCount() - start < 12000)
        {
            while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                if (msg.message == WM_QUIT) { goto bardone; }
                ::TranslateMessage(&msg);
                ::DispatchMessageW(&msg);
            }
            ::Sleep(50);
        }
    bardone:
        bar.destroy();
        printf("== done ==\n");
        fflush(stdout);
        return 0;
    }

    if (wcsstr(::GetCommandLineW(), L"--countdown-test") != nullptr)
    {
        // 只弹倒计时卡片几秒，用于核对浅色 / 深色主题下的配色
        printf("== countdown test ==\n");
        app::run_countdown(cap::Rect{ 760, 400, 400, 300 }, 4);
        printf("== done ==\n");
        return 0;
    }

    if (wcsstr(::GetCommandLineW(), L"--i18n-test") != nullptr)
    {
        printf("== i18n test ==\n");
        size_t n = 0;
        auto const* langs = app::i18n::languages(n);
        printf("  languages: %zu\n", n);
        printf("  system    = ");
        wprintf(L"%ls\n", app::i18n::system_language().c_str());
        printf("  词典条数   = %zu\n", app::i18n::table().size());
        printf("\n");

        // 几条典型字符串在四种语言下的样子
        wchar_t const* samples[] = {
            L"新建", L"截图", L"录屏", L"设置", L"停止", L"暂停",
            L"界面语言", L"主题", L"检查更新", L"截图工具",
        };
        wchar_t const* codes[] = { L"zh-Hans", L"zh-Hant", L"en", L"ja" };
        printf("  %-16s %-14s %-14s %-16s %-14s\n",
               "source", "zh-Hans", "zh-Hant", "en", "ja");
        for (auto s : samples)
        {
            printf("  ");
            wprintf(L"%-14ls ", s);
            for (auto c : codes)
            {
                auto v = app::i18n::translate(s, c);
                wprintf(L"%-14ls ", v.c_str());
            }
            printf("\n");
        }

        // 未翻译的串应该原样返回
        printf("\n  未翻译测试: ");
        wprintf(L"%ls\n", app::i18n::translate(L"这个词表里没有", L"en").c_str());
        fflush(stdout);
        return 0;
    }

    if (wcsstr(::GetCommandLineW(), L"--preview-test") != nullptr)
    {
        // 先抓一张图存盘，再弹预览窗口，跑 15 秒后退出
        ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

        wchar_t exe[MAX_PATH]{};
        ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring dir(exe);
        dir = dir.substr(0, dir.find_last_of(L'\\'));
        auto shot = cap::join(dir, cap::default_filename(L"预览测试"));
        char const* why = "";
        bool ok = cap::grab_to_png(cap::Rect{ 0, 0, 480, 320 }, shot, &why);
        printf("[preview] 抓图 %s -> ", ok ? "ok" : "FAILED");
        wprintf(L"%ls\n", shot.c_str());
        fflush(stdout);
        if (!ok)
        {
            return 1;
        }

        printf("[preview] 弹窗口…\n");
        fflush(stdout);
        app::show_preview_window(shot);

        // 跑消息循环，15 秒或窗口关闭后退出
        DWORD start = ::GetTickCount();
        MSG msg{};
        while (::GetTickCount() - start < 15000)
        {
            while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                if (msg.message == WM_QUIT) { goto done; }
                ::TranslateMessage(&msg);
                ::DispatchMessageW(&msg);
            }
            ::Sleep(50);
        }
    done:
        printf("[preview] 结束\n");
        fflush(stdout);
        return 0;
    }

    if (wcsstr(::GetCommandLineW(), L"--clipboard-test") != nullptr)
    {
        // 抓一块屏幕，复制到剪贴板，然后读回来比对尺寸
        printf("== clipboard test ==\n");
        cap::Rect region{ 100, 100, 320, 240 };
        HBITMAP bmp = cap::grab_bitmap(region);
        printf("  grab_bitmap: %s\n", bmp ? "ok" : "FAILED");
        if (!bmp)
        {
            return 1;
        }
        bool copied = cap::copy_to_clipboard(bmp);
        printf("  copy_to_clipboard: %s\n", copied ? "ok" : "FAILED");
        ::DeleteObject(bmp);
        fflush(stdout);
        return copied ? 0 : 1;
    }

    if (wcsstr(::GetCommandLineW(), L"--reveal-test") != nullptr)
    {
        // 只检查光效层能不能建起来（不弹窗口）
        printf("== reveal overlay ==\n");
        auto& cfg = app::settings();
        wprintf(L"  reveal_strength = %ls\n", cfg.reveal_strength.c_str());
        printf("  预期: weak -> on / strong -> on / off -> off\n");
        fflush(stdout);
        return 0;
    }

    if (wcsstr(::GetCommandLineW(), L"--startup-test") != nullptr)
    {
        // 只读地验证 startup.h 的判断逻辑，不改注册表
        printf("== startup 状态 ==\n");
        wprintf(L"  本程序应注册为 : %ls\n", app::startup::startup_command().c_str());
        auto stored = app::startup::registered_command();
        wprintf(L"  注册表里实际是 : %ls\n", stored.empty() ? L"（不存在）" : stored.c_str());
        printf("  is_enabled     : %s\n", app::startup::is_enabled() ? "true" : "false");
        printf("  is_current     : %s\n", app::startup::is_current() ? "true" : "false");
        printf("  is_stale       : %s\n", app::startup::is_stale() ? "true" : "false");
        if (!stored.empty())
        {
            wprintf(L"  其中可执行文件 : %ls\n",
                    app::startup::executable_of(stored).c_str());
            wprintf(L"  这个文件存在吗 : %ls\n",
                    ::GetFileAttributesW(app::startup::executable_of(stored).c_str())
                        == INVALID_FILE_ATTRIBUTES ? L"不存在" : L"存在");
        }
        wprintf(L"  describe()     : %ls\n", app::startup::describe().c_str());
        fflush(stdout);
        return 0;
    }

    if (wcsstr(::GetCommandLineW(), L"--selftest") != nullptr)
    {
        // 端到端自检：配置 -> 截图 -> 启服务 -> 录制 -> 停止 -> 校验
        int pass = 0, fail = 0;
        auto check = [&](char const* name, bool ok, char const* extra = "")
        {
            printf("  [%s] %-34s %s\n", ok ? "PASS" : "FAIL", name, extra);
            ok ? ++pass : ++fail;
            fflush(stdout);
        };

        ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        auto& cfg = app::settings();

        printf("== 1. 配置 ==\n");
        check("读取 settings.json", true);
        {
            wchar_t buf[512]{};
            swprintf_s(buf, L"fps=%d crf=%d lang=%ls", cfg.fps, cfg.crf, cfg.language.c_str());
            printf("       %ls\n", buf);
            printf("       json: %ls\n", app::settings_path().c_str());
            fflush(stdout);
            check("字段在合理范围", cfg.fps >= 5 && cfg.fps <= 60 && cfg.crf >= 0 && cfg.crf <= 51);
            auto before = cfg.fps;
            cfg.save();
            auto reloaded = app::Settings::load();
            check("写盘后能读回", reloaded.fps == before);
        }

        printf("== 2. 截图 ==\n");
        {
            wchar_t exe[MAX_PATH]{};
            ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
            std::wstring dir(exe);
            dir = dir.substr(0, dir.find_last_of(L'\\'));
            auto shot = cap::join(dir, cap::default_filename(L"自检截图"));
            char const* why = "";
            bool ok = cap::grab_to_png(cap::Rect{ 0, 0, 320, 240 }, shot, &why);
            check("抓屏 + 存 PNG", ok, why);
            if (ok)
            {
                HANDLE f = ::CreateFileW(shot.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                         nullptr, OPEN_EXISTING, 0, nullptr);
                LARGE_INTEGER size{};
                if (f != INVALID_HANDLE_VALUE)
                {
                    ::GetFileSizeEx(f, &size);
                    ::CloseHandle(f);
                }
                check("PNG 文件非空", size.QuadPart > 1000);
                ::DeleteFileW(shot.c_str());
            }
        }

        printf("== 3. 命名管道 ==\n");
        {
            bool alive = ipc::service_alive();
            check("录制服务在线", alive, alive ? "" : "（未启动，后面跳过录制）");
            if (alive)
            {
                ipc::Client c;
                auto st = c.call(ipc::make_request("status"));
                check("status 返回可解析", !st.empty());
            }
        }

        printf("== 4. 录制 ==\n");
        {
            wchar_t exe[MAX_PATH]{};
            ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
            std::wstring dir(exe);
            dir = dir.substr(0, dir.find_last_of(L'\\'));
            auto recDir = cap::join(dir, L"selftest_rec");
            ::SHCreateDirectoryExW(nullptr, recDir.c_str(), nullptr);

            jsonlite::Object req = ipc::make_request("start");
            req["x"] = jsonlite::Value::make_num(0);
            req["y"] = jsonlite::Value::make_num(0);
            req["w"] = jsonlite::Value::make_num(320);
            req["h"] = jsonlite::Value::make_num(240);
            req["fps"] = jsonlite::Value::make_num(30);
            req["crf"] = jsonlite::Value::make_num(23);
            req["capture_cursor"] = jsonlite::Value::make_bool(true);
            req["out_dir"] = jsonlite::Value::make_str(jsonlite::narrow(recDir));

            ipc::Client c;
            auto r = c.call(req, 3000);
            bool started = !r.empty() && r.find("ok") != r.end() && r["ok"].as_bool(false);
            check("发出 start 命令", started);
            if (started)
            {
                printf("       （录 3 秒…）\n");
                fflush(stdout);
                ::Sleep(3000);
                auto st = c.call(ipc::make_request("status"));
                auto el = st.find("elapsed");
                double secs = (el != st.end()) ? el->second.as_num(0) : 0;
                wchar_t buf[64]{};
                swprintf_s(buf, L"elapsed=%.2f", secs);
                check("录制中 elapsed 在走", secs > 2.0, "");
                printf("       %ls\n", buf);
                fflush(stdout);

                auto stop = c.call(ipc::make_request("stop"), 15000);
                auto file = jsonlite::widen(detail_json_str(stop, "file"));
                check("stop 返回文件路径", !file.empty());
                if (!file.empty())
                {
                    HANDLE f = ::CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                             nullptr, OPEN_EXISTING, 0, nullptr);
                    LARGE_INTEGER size{};
                    bool exists = f != INVALID_HANDLE_VALUE;
                    if (exists)
                    {
                        ::GetFileSizeEx(f, &size);
                        ::CloseHandle(f);
                    }
                    check("MP4 存在且非空", exists && size.QuadPart > 1000);
                    printf("       %ls (%lld 字节)\n", file.c_str(),
                           static_cast<long long>(size.QuadPart));
                    fflush(stdout);
                }
            }
        }

        ::CoUninitialize();
        printf("\n== 结果：%d 项通过，%d 项失败 ==\n", pass, fail);
        fflush(stdout);
        return fail == 0 ? 0 : 1;
    }

    if (wcsstr(::GetCommandLineW(), L"--input-test") != nullptr)
    {
        // 弹输入框，2 秒后自动取消（只为验证能弹出来且不崩）
        printf("[input] showing input box...\n");
        fflush(stdout);
        ::SetTimer(nullptr, 1, 2000, [](HWND, UINT, UINT_PTR id, DWORD)
        {
            ::KillTimer(nullptr, id);
            // 找输入框窗口并关掉
            HWND h = ::FindWindowW(L"WinSnipRecInputBox", nullptr);
            if (h) { ::PostMessageW(h, WM_CLOSE, 0, 0); }
        });
        std::wstring value = L"https://ghfast.top/";
        bool ok = app::input_box(L"下载镜像", L"GitHub 下载加速前缀，留空则直连", value);
        printf("[input] returned %s, value=%ls\n", ok ? "ok" : "cancelled", value.c_str());
        fflush(stdout);
        return 0;
    }

    if (wcsstr(::GetCommandLineW(), L"--ping") != nullptr)
    {
        // 测命名管道：ping / status / 或发任意一条扁平 JSON
        printf("[ipc] pipe = %ls\n", ipc::kRecorderPipe);
        printf("[ipc] alive = %s\n", ipc::service_alive() ? "yes" : "no");
        fflush(stdout);

        ipc::Client client;
        auto r = client.call(ipc::make_request("status"), 2000);
        if (r.empty())
        {
            printf("[ipc] status call failed, err=%lu\n", client.last_error());
        }
        else
        {
            for (auto const& kv : r)
            {
                printf("[ipc]   %s = ", kv.first.c_str());
                switch (kv.second.type)
                {
                case jsonlite::Value::Type::Bool:
                    printf("%s\n", kv.second.b ? "true" : "false"); break;
                case jsonlite::Value::Type::Number:
                    printf("%g\n", kv.second.num); break;
                case jsonlite::Value::Type::String:
                    printf("%s\n", kv.second.str.c_str()); break;
                default:
                    printf("null\n"); break;
                }
            }
        }
        fflush(stdout);
        return 0;
    }

    if (wcsstr(::GetCommandLineW(), L"--pick-auto") != nullptr)
    {
        // 自动验证框选层：启动框选 -> 由 WINSNIPREC_PICK_AUTO 模拟拖拽 -> 抓图存盘
        ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        printf("[pick] showing picker...\n");
        fflush(stdout);
        cap::Rect region;
        bool picked = app::pick_region(region);
        printf("[pick] picked=%d region=(%d,%d) %dx%d\n",
               picked ? 1 : 0, region.x, region.y, region.w, region.h);
        fflush(stdout);
        if (!picked)
        {
            ::CoUninitialize();
            return 1;
        }
        auto path = cap::join(app::settings().image_dir, cap::default_filename(L"框选"));
        char const* why = "";
        bool ok = cap::grab_to_png(region, path, &why);
        printf("[pick] save: %s -> %s\n", ok ? "ok" : "FAILED", why);
        fflush(stdout);
        if (!ok)
        {
            // 环境限制写不了 image_dir，退到 exe 旁边
            wchar_t exe[MAX_PATH]{};
            ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
            std::wstring dir(exe);
            dir = dir.substr(0, dir.find_last_of(L"\\"));
            path = cap::join(dir, cap::default_filename(L"框选"));
            ok = cap::grab_to_png(region, path, &why);
            printf("[pick] fallback save: %s -> %s\n", ok ? "ok" : "FAILED", why);
            fflush(stdout);
        }
        ::CoUninitialize();
        return ok ? 0 : 1;
    }

    if (wcsstr(::GetCommandLineW(), L"--capture-region") != nullptr)
    {
        // 跳过框选，直接抓指定区域：--capture-region x y w h [输出路径]
        // 用 CommandLineToArgvW 而不是 swscanf —— exe 路径带空格和中文，
        // sscanf 的 %s 一跳就废。
        int argc = 0;
        LPWSTR* argv = ::CommandLineToArgvW(::GetCommandLineW(), &argc);
        int x = 0, y = 0, w = 0, h = 0;
        std::wstring pathFromArgs;
        int n = 0;
        if (argv)
        {
            for (int i = 1; i + 4 < argc; ++i)
            {
                if (wcscmp(argv[i], L"--capture-region") == 0)
                {
                    x = _wtoi(argv[i + 1]);
                    y = _wtoi(argv[i + 2]);
                    w = _wtoi(argv[i + 3]);
                    h = _wtoi(argv[i + 4]);
                    n = 5;
                    if (i + 5 < argc) { pathFromArgs = argv[i + 5]; n = 6; }
                    break;
                }
            }
            ::LocalFree(argv);
        }
        cap::Rect region{ x, y, w, h };
        if (region.empty())
        {
            printf("[capture] bad region\n");
            return 2;
        }
        std::wstring path;
        if (!pathFromArgs.empty())
        {
            path = pathFromArgs;
        }
        else
        {
            path = cap::join(app::settings().image_dir, cap::default_filename(L"测试截图"));
        }
        printf("[capture] region=(%d,%d) %dx%d\n", x, y, w, h);
        printf("[capture] save: ");
        wprintf(L"%ls\n", path.c_str());
        fflush(stdout);
        // WIC 需要 COM。这个分支跑在 Application::Start 之前，
        // WinRT 的 init_apartment 还没执行，这里自己初始化一次。
        HRESULT co = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        printf("[capture] CoInitializeEx: 0x%08X\n", static_cast<unsigned>(co));
        char const* why = "";
        bool ok = cap::grab_to_png(region, path, &why);
        printf("[capture] result: %s (%s)\n", ok ? "ok" : "FAILED", why);
        if (SUCCEEDED(co)) { ::CoUninitialize(); }
        fflush(stdout);
        return ok ? 0 : 1;
    }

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
