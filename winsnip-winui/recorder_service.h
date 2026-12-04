// recorder_service.h —— 启动 / 探测 Python 录制服务
//
// 录制核心在 tools/recorder_service.py 里，通过命名管道对话（见 pipe_client.h）。
// 这里只管把那个进程拉起来。
//
// 原来这段逻辑在 record_page.h 里，但单页布局之后那个页面没用了，
// 功能挪到这里，由「更多」菜单的「启动录制服务」调用。
#pragma once

#include <windows.h>
#include <shellapi.h>

#include <string>

#include "pipe_client.h"

namespace app
{

// 项目根 = exe 往上三级（out → winsnip-winui → 项目根）
inline std::wstring project_root_dir()
{
    wchar_t exe[MAX_PATH]{};
    ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe);
    for (int i = 0; i < 3; ++i)
    {
        auto slash = dir.find_last_of(L'\\');
        if (slash == std::wstring::npos) { break; }
        dir = dir.substr(0, slash);
    }
    return dir;
}

inline std::wstring service_script_path()
{
    return project_root_dir() + L"\\tools\\recorder_service.py";
}

// 优先用项目里的 venv
inline std::wstring python_exe_path()
{
    // .venv 在项目根的上一级（桌面\AI制作\DeepSeek Harness制作\.venv）
    std::wstring base = project_root_dir();
    for (int i = 0; i < 2; ++i)
    {
        auto slash = base.find_last_of(L'\\');
        if (slash == std::wstring::npos) { break; }
        base = base.substr(0, slash);
    }
    std::wstring candidate = base + L"\\.venv\\Scripts\\python.exe";
    if (::GetFileAttributesW(candidate.c_str()) != INVALID_FILE_ATTRIBUTES)
    {
        return candidate;
    }
    return L"python";
}

// 安装版里录制服务被打成 WinSnipRecRecorder.exe，放在 exe 旁边的 recorder\ 子目录
inline std::wstring bundled_recorder_path()
{
    wchar_t exe[MAX_PATH]{};
    ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe);
    dir = dir.substr(0, dir.find_last_of(L'\\'));
    // 两种可能布局都试：recorder\ 子目录、或直接同目录
    std::wstring a = dir + L"\\recorder\\WinSnipRecRecorder.exe";
    if (::GetFileAttributesW(a.c_str()) != INVALID_FILE_ATTRIBUTES)
    {
        return a;
    }
    std::wstring b = dir + L"\\WinSnipRecRecorder.exe";
    if (::GetFileAttributesW(b.c_str()) != INVALID_FILE_ATTRIBUTES)
    {
        return b;
    }
    return {};
}

// 后台启动录制服务（不显示控制台窗口）
//
// 有两条路：
//   1. 安装版：exe 旁边有 WinSnipRecRecorder.exe（PyInstaller onedir 产物），直接跑它
//      —— 不依赖用户装 Python
//   2. 开发版：没有那个 exe，退回用项目 venv 里的 python 跑 tools\recorder_service.py
inline bool spawn_recorder_service(std::wstring* err = nullptr)
{
    auto bundled = bundled_recorder_path();
    if (!bundled.empty())
    {
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        std::wstring cmdline = L"\"" + bundled + L"\"";
        std::wstring mutableCmd = cmdline;
        if (!::CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE,
                              CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        {
            if (err)
            {
                wchar_t buf[256]{};
                swprintf_s(buf, L"启动 %ls 失败 err=%lu",
                           bundled.c_str(), ::GetLastError());
                *err = buf;
            }
            return false;
        }
        ::CloseHandle(pi.hThread);
        ::CloseHandle(pi.hProcess);
        return true;
    }

    auto script = service_script_path();
    if (::GetFileAttributesW(script.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        if (err) { *err = L"找不到录制服务：既没有 WinSnipRecRecorder.exe，也没有 " + script; }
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

}  // namespace app
