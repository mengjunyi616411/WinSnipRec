// record_page.h —— 「录屏」页
//
// 真正的录制跑在 Python 侧（tools/recorder_service.py），这里只负责：
//   · 启动/检测那个服务进程
//   · 框选区域后把 start/pause/resume/stop 发过去
//   · 把状态显示出来
//
// 为什么录制核心留在 Python：mss + ffmpeg 管道那一套已经在
// winsnip/core/ 里跑通并测过（52 KB 的 recorder.py），C++ 侧重写一遍没有收益。
// 这就是 docs/winui3-compat.md 里说的混合架构。
#pragma once

#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <string>

#include "capture.h"
#include "config.h"
#include "json_lite.h"
#include "pipe_client.h"
#include "region_picker.h"
#include "ui.h"

namespace app
{

namespace detail
{

inline std::wstring service_script_path()
{
    // tools/recorder_service.py 在项目根下。exe 在 winsnip-winui/out/，
    // 所以往上三级就是项目根。
    wchar_t exe[MAX_PATH]{};
    ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe);
    dir = dir.substr(0, dir.find_last_of(L'\\'));       // out
    dir = dir.substr(0, dir.find_last_of(L'\\'));       // winsnip-winui
    dir = dir.substr(0, dir.find_last_of(L'\\'));       // 项目根
    return dir + L"\\tools\\recorder_service.py";
}

inline std::wstring python_exe_path()
{
    // 优先用项目里的 venv
    wchar_t exe[MAX_PATH]{};
    ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe);
    dir = dir.substr(0, dir.find_last_of(L'\\'));
    dir = dir.substr(0, dir.find_last_of(L'\\'));
    dir = dir.substr(0, dir.find_last_of(L'\\'));       // 项目根
    // 项目根的上两级是 .venv 所在目录
    std::wstring venv = dir;
    for (int i = 0; i < 2; ++i)
    {
        auto slash = venv.find_last_of(L'\\');
        if (slash == std::wstring::npos) { break; }
        venv = venv.substr(0, slash);
    }
    std::wstring candidate = venv + L"\\.venv\\Scripts\\python.exe";
    if (::GetFileAttributesW(candidate.c_str()) != INVALID_FILE_ATTRIBUTES)
    {
        return candidate;
    }
    return L"python";
}

// 后台启动录制服务（不显示控制台窗口）
inline bool spawn_service(std::wstring* err = nullptr)
{
    auto script = service_script_path();
    if (::GetFileAttributesW(script.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        if (err) { *err = L"找不到 " + script; }
        return false;
    }
    auto python = python_exe_path();
    std::wstring cmdline = L"\"" + python + L"\" \"" + script + L"\"";

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};

    std::wstring mutableCmd = cmdline;   // CreateProcessW 要可写缓冲
    BOOL ok = ::CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE,
                               CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    if (!ok)
    {
        if (err)
        {
            wchar_t buf[128]{};
            swprintf_s(buf, L"CreateProcessW 失败 err=%lu", ::GetLastError());
            *err = buf;
        }
        return false;
    }
    ::CloseHandle(pi.hThread);
    ::CloseHandle(pi.hProcess);
    return true;
}

inline std::string trim_state(jsonlite::Object const& r)
{
    auto it = r.find("state");
    return it != r.end() ? it->second.as_str("idle") : std::string("idle");
}

inline std::string json_str(jsonlite::Object const& r, char const* key)
{
    auto it = r.find(key);
    return (it != r.end() && it->second.type == jsonlite::Value::Type::String)
               ? it->second.str
               : std::string();
}

inline double json_num(jsonlite::Object const& r, char const* key, double def = 0.0)
{
    auto it = r.find(key);
    return it != r.end() ? it->second.as_num(def) : def;
}

// 状态文字
inline std::wstring state_text(std::string const& s)
{
    if (s == "recording") { return L"录制中"; }
    if (s == "paused") { return L"已暂停"; }
    if (s == "stopping") { return L"正在收尾…"; }
    if (s == "error") { return L"出错了"; }
    return L"空闲";
}

}  // namespace detail

inline ui::ctl::StackPanel MakeRecordPage()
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

    auto title = ui::Title(L"录屏");
    title.Foreground(fg1);
    sp.Children().Append(title);

    auto desc = ui::Body(L"框选区域录制，输出 H.264 MP4。录制核心在 Python 服务里跑。");
    desc.Foreground(fg2);
    sp.Children().Append(desc);

    // 服务状态
    auto svcLine = ui::Caption(L"录制服务：正在检测…");
    svcLine.Foreground(fg2);
    svcLine.Margin({ 0, ui::theme::space_8, 0, 0 });
    sp.Children().Append(svcLine);

    // 录制状态
    auto stateLine = ui::Body(L"状态：空闲");
    stateLine.Foreground(fg1);
    stateLine.Margin({ 0, ui::theme::space_12, 0, 0 });
    sp.Children().Append(stateLine);

    auto infoLine = ui::Caption(L"");
    infoLine.Foreground(fg2);
    sp.Children().Append(infoLine);

    // ---- 按钮 ----
    auto btnRow = ui::ctl::StackPanel();
    btnRow.Orientation(ui::ctl::Orientation::Horizontal);
    btnRow.Spacing(ui::theme::space_8);
    btnRow.Margin({ 0, ui::theme::space_16, 0, 0 });

    // 刷一次界面状态
    auto refresh = [stateLine, infoLine, fg1, fg2]()
    {
        ipc::Client client;
        auto r = client.call(ipc::make_request("status"));
        if (r.empty())
        {
            stateLine.Text(L"状态：录制服务没在跑");
            stateLine.Foreground(fg2);
            infoLine.Text(L"");
            return std::string("idle");
        }
        auto state = detail::trim_state(r);
        stateLine.Text(L"状态：" + detail::state_text(state));
        stateLine.Foreground(fg1);

        auto file = jsonlite::widen(detail::json_str(r, "file"));
        auto elapsed = detail::json_num(r, "elapsed");
        auto frames = detail::json_num(r, "frames");
        wchar_t buf[512]{};
        if (state == "recording" || state == "paused")
        {
            swprintf_s(buf, L"已录 %.1f 秒 · %d 帧\n%ls", elapsed,
                       static_cast<int>(frames), file.c_str());
        }
        else if (!file.empty())
        {
            swprintf_s(buf, L"上一次输出：%ls", file.c_str());
        }
        infoLine.Text(buf);
        infoLine.Foreground(fg2);
        return state;
    };

    // 启动服务
    auto startSvcBtn = ui::MakeButton(L"启动录制服务");
    startSvcBtn.Tapped([svcLine, refresh](
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::Input::TappedRoutedEventArgs const&)
    {
        if (ipc::service_alive())
        {
            svcLine.Text(L"录制服务：已在运行");
            refresh();
            return;
        }
        std::wstring err;
        if (!detail::spawn_service(&err))
        {
            svcLine.Text(L"录制服务：启动失败 —— " + err);
            return;
        }
        // 给它一点时间建好管道
        ::Sleep(1200);
        svcLine.Text(ipc::service_alive() ? L"录制服务：已启动 ✓"
                                          : L"录制服务：启动了但连不上");
        refresh();
    });
    btnRow.Children().Append(startSvcBtn);

    // 开始录制
    auto recBtn = ui::MakeButton(L"开始录制", true, c.accent);
    recBtn.Tapped([stateLine, infoLine, svcLine, refresh, fg1, fg2](
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::Input::TappedRoutedEventArgs const&)
    {
        if (!ipc::service_alive())
        {
            svcLine.Text(L"录制服务：没在跑，先点左边的「启动录制服务」");
            return;
        }
        // 先框选
        cap::Rect region;
        if (!pick_region(region))
        {
            stateLine.Text(L"状态：已取消");
            stateLine.Foreground(fg2);
            return;
        }

        auto& s = settings();
        jsonlite::Object req = ipc::make_request("start");
        req["x"] = jsonlite::Value::make_num(region.x);
        req["y"] = jsonlite::Value::make_num(region.y);
        req["w"] = jsonlite::Value::make_num(region.w);
        req["h"] = jsonlite::Value::make_num(region.h);
        req["fps"] = jsonlite::Value::make_num(s.fps);
        req["crf"] = jsonlite::Value::make_num(s.crf);
        req["capture_cursor"] = jsonlite::Value::make_bool(s.capture_cursor);
        req["out_dir"] = jsonlite::Value::make_str(jsonlite::narrow(s.video_dir));

        ipc::Client client;
        auto r = client.call(req, 3000);
        if (r.empty())
        {
            stateLine.Text(L"状态：发给录制服务失败");
            stateLine.Foreground(fg2);
            return;
        }
        auto ok = r.find("ok") != r.end() && r["ok"].as_bool(false);
        if (!ok)
        {
            auto e = jsonlite::widen(detail::json_str(r, "error"));
            stateLine.Text(L"状态：启动失败 —— " + e);
            stateLine.Foreground(fg2);
            return;
        }
        refresh();
    });
    btnRow.Children().Append(recBtn);

    // 暂停 / 继续
    auto pauseBtn = ui::MakeButton(L"暂停");
    pauseBtn.Tapped([refresh](
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::Input::TappedRoutedEventArgs const&)
    {
        ipc::Client client;
        auto st = client.call(ipc::make_request("status"));
        auto state = detail::trim_state(st);
        if (state == "recording")
        {
            client.call(ipc::make_request("pause"));
        }
        else if (state == "paused")
        {
            client.call(ipc::make_request("resume"));
        }
        refresh();
    });
    btnRow.Children().Append(pauseBtn);

    // 停止
    auto stopBtn = ui::MakeButton(L"停止");
    stopBtn.Tapped([refresh](
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::Input::TappedRoutedEventArgs const&)
    {
        ipc::Client client;
        auto r = client.call(ipc::make_request("stop"), 5000);
        refresh();
        auto file = jsonlite::widen(detail::json_str(r, "file"));
        if (!file.empty() && settings().open_folder_when_done)
        {
            ::ShellExecuteW(nullptr, L"open", L"explorer.exe",
                            (L"/select,\"" + file + L"\"").c_str(),
                            nullptr, SW_SHOWNORMAL);
        }
    });
    btnRow.Children().Append(stopBtn);

    // 刷新
    auto refreshBtn = ui::MakeButton(L"刷新状态");
    refreshBtn.Tapped([refresh](
        winrt::Windows::Foundation::IInspectable const&,
        winrt::Microsoft::UI::Xaml::Input::TappedRoutedEventArgs const&)
    {
        refresh();
    });
    btnRow.Children().Append(refreshBtn);

    sp.Children().Append(btnRow);

    // 首次进来先探一次
    {
        bool alive = ipc::service_alive();
        svcLine.Text(alive ? L"录制服务：已连接 ✓"
                           : L"录制服务：没在跑（点「启动录制服务」）");
        refresh();
    }

    // 说明
    auto hintBox = ui::ctl::StackPanel();
    hintBox.Spacing(ui::theme::space_4);
    hintBox.Margin({ 0, ui::theme::space_24, 0, 0 });

    auto hintTitle = ui::BodyStrong(L"说明");
    hintTitle.Foreground(fg1);
    hintBox.Children().Append(hintTitle);

    for (auto const& line : {
             L"· 录制核心跑在 Python 侧（tools/recorder_service.py）",
             L"· 通过命名管道 \\\\.\\pipe\\WinSnipRecRecorder 通信，JSON 协议",
             L"· 帧率 / 画质 / 光标 / 输出目录都取自设置页的配置",
             L"· 输出目录：" })
    {
        auto t = ui::Caption(line);
        t.Foreground(fg2);
        hintBox.Children().Append(t);
    }
    auto dirLine = ui::Caption(cfg.video_dir);
    dirLine.Foreground(accent);
    hintBox.Children().Append(dirLine);

    sp.Children().Append(hintBox);
    return sp;
}

}  // namespace app
