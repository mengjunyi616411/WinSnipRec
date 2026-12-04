// startup.h —— 开机自启
//
// 和 Python 版 winsnip/startup.py 共用同一个注册表项：
//   HKCU\Software\Microsoft\Windows\CurrentVersion\Run
//   值名 WinSnipRec
//   值   "C:\...\shell.exe" --tray
//
// 用 HKCU 不需要管理员权限，托盘类工具基本都注册在这里。
// 两版共用同一个值名，所以在任意一边开关，另一边都能看到状态
// —— 但要注意值里存的是**各自的 exe 路径**，所以切换实现时会被改写。
#pragma once

#include <windows.h>

#include <string>

namespace app
{

namespace startup
{

inline constexpr wchar_t const* kRunKeyPath =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline constexpr wchar_t const* kValueName = L"WinSnipRec";
inline constexpr wchar_t const* kTrayArg = L"--tray";

// 当前进程应该注册的命令行："<exe>" --tray
inline std::wstring startup_command()
{
    wchar_t exe[MAX_PATH]{};
    ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
    return L"\"" + std::wstring(exe) + L"\" " + kTrayArg;
}

// 已注册的命令（没有则空）
inline std::wstring registered_command()
{
    HKEY key = nullptr;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_READ, &key) != ERROR_SUCCESS)
    {
        return {};
    }
    wchar_t buf[2048]{};
    DWORD size = sizeof(buf);
    DWORD type = 0;
    std::wstring out;
    if (::RegQueryValueExW(key, kValueName, nullptr, &type,
                           reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS
        && (type == REG_SZ || type == REG_EXPAND_SZ))
    {
        out = buf;
    }
    ::RegCloseKey(key);
    return out;
}

inline bool is_enabled()
{
    return !registered_command().empty();
}

// 从命令行里取第一个 token（可带引号）
inline std::wstring executable_of(std::wstring const& command)
{
    if (command.empty())
    {
        return {};
    }
    if (command[0] == L'"')
    {
        auto end = command.find(L'"', 1);
        return (end != std::wstring::npos) ? command.substr(1, end - 1) : command;
    }
    auto sp = command.find(L' ');
    return (sp != std::wstring::npos) ? command.substr(0, sp) : command;
}

// 注册的项指向的就是当前这份程序
inline bool is_current()
{
    auto stored = registered_command();
    if (stored.empty())
    {
        return false;
    }
    auto a = stored;
    auto b = startup_command();
    // 大小写不敏感比较
    return _wcsicmp(a.c_str(), b.c_str()) == 0;
}

// 注册了但指向的程序已经不存在
inline bool is_stale()
{
    auto stored = registered_command();
    if (stored.empty())
    {
        return false;
    }
    auto exe = executable_of(stored);
    if (exe.empty())
    {
        return false;
    }
    return ::GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES;
}

// 开。返回 (成功, 消息)
inline std::pair<bool, std::wstring> enable()
{
    auto cmd = startup_command();
    HKEY key = nullptr;
    auto rc = ::RegCreateKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, nullptr,
                                REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr,
                                &key, nullptr);
    if (rc != ERROR_SUCCESS)
    {
        wchar_t buf[128]{};
        swprintf_s(buf, L"打不开注册表 err=%ld", rc);
        return { false, buf };
    }
    rc = ::RegSetValueExW(key, kValueName, 0, REG_SZ,
                          reinterpret_cast<BYTE const*>(cmd.c_str()),
                          static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    ::RegCloseKey(key);
    if (rc != ERROR_SUCCESS)
    {
        wchar_t buf[128]{};
        swprintf_s(buf, L"写注册表失败 err=%ld", rc);
        return { false, buf };
    }
    return { true, cmd };
}

// 关。返回 (成功, 消息)
inline std::pair<bool, std::wstring> disable()
{
    HKEY key = nullptr;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_SET_VALUE, &key)
        != ERROR_SUCCESS)
    {
        return { true, L"原本就没有开启" };
    }
    auto rc = ::RegDeleteValueW(key, kValueName);
    ::RegCloseKey(key);
    if (rc == ERROR_FILE_NOT_FOUND)
    {
        return { true, L"原本就没有开启" };
    }
    if (rc != ERROR_SUCCESS)
    {
        wchar_t buf[128]{};
        swprintf_s(buf, L"删除注册表项失败 err=%ld", rc);
        return { false, buf };
    }
    return { true, L"已关闭" };
}

// 切换
inline std::pair<bool, std::wstring> toggle()
{
    return is_enabled() ? disable() : enable();
}

// 路径太长时省略中间，给界面用
inline std::wstring short_path(std::wstring const& path, size_t limit = 52)
{
    if (path.size() <= limit)
    {
        return path;
    }
    size_t head = (limit / 2 > 2) ? (limit / 2 - 2) : 8;
    size_t tail = (limit > head + 1) ? (limit - head - 1) : 8;
    return path.substr(0, head) + L"…" + path.substr(path.size() - tail);
}

// 一行说明（照 Python 版 describe()）
inline std::wstring describe()
{
    auto stored = registered_command();
    if (stored.empty())
    {
        return L"关闭时登录 Windows 不会自动运行";
    }
    if (is_stale())
    {
        return L"已开启，但指向的程序已不存在：" + short_path(executable_of(stored));
    }
    if (!is_current())
    {
        return L"已开启（指向另一份程序）：" + short_path(executable_of(stored));
    }
    return L"已开启：登录后静默运行在通知区域 · " + short_path(executable_of(stored));
}

}  // namespace startup
}  // namespace app
