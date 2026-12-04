// hotkeys.h —— 全局热键
//
// 用 RegisterHotKey + 一个独立的消息窗口。为什么不子类化 WinUI 的窗口：
//   · WinUI 3 的 Window 拿到底层 HWND 要走 GetWindowFromWindowId，
//     再 SetWindowSubclass 抢它的 WndProc，容易和 XAML 自己的消息处理打架
//   · 独立线程 + 独立窗口职责单一，崩了也不影响 UI 线程
//
// 热键字符串格式（和 Python 版 settings.py 里存的一致）："Ctrl+Alt+S"
//   · 修饰键：Ctrl / Control / Alt / Shift / Win
//   · 主键：A-Z、0-9、F1-F24、Space、Esc、Enter、Tab 之类常见名
#pragma once

#include <windows.h>

#include <atomic>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace app
{

// 把一个修饰键名转成 MOD_* 位
inline UINT parse_modifier(std::wstring const& name)
{
    if (_wcsicmp(name.c_str(), L"ctrl") == 0 || _wcsicmp(name.c_str(), L"control") == 0)
    {
        return MOD_CONTROL;
    }
    if (_wcsicmp(name.c_str(), L"alt") == 0) { return MOD_ALT; }
    if (_wcsicmp(name.c_str(), L"shift") == 0) { return MOD_SHIFT; }
    if (_wcsicmp(name.c_str(), L"win") == 0 || _wcsicmp(name.c_str(), L"meta") == 0)
    {
        return MOD_WIN;
    }
    return 0;
}

// 主键名 -> VK。认不出返回 0。
inline UINT parse_key(std::wstring const& name)
{
    if (name.empty())
    {
        return 0;
    }
    // 单字符：字母或数字
    if (name.size() == 1)
    {
        wchar_t c = name[0];
        if (c >= L'a' && c <= L'z') { return static_cast<UINT>(c - L'a' + 'A'); }
        if (c >= L'A' && c <= L'Z') { return static_cast<UINT>(c); }
        if (c >= L'0' && c <= L'9') { return static_cast<UINT>(c); }
    }
    // F1..F24
    if ((name[0] == L'F' || name[0] == L'f') && name.size() <= 3)
    {
        int n = _wtoi(name.c_str() + 1);
        if (n >= 1 && n <= 24) { return VK_F1 + static_cast<UINT>(n) - 1; }
    }
    struct Named { wchar_t const* name; UINT vk; };
    static Named const table[] = {
        { L"space", VK_SPACE }, { L"esc", VK_ESCAPE }, { L"escape", VK_ESCAPE },
        { L"enter", VK_RETURN }, { L"return", VK_RETURN }, { L"tab", VK_TAB },
        { L"backspace", VK_BACK }, { L"delete", VK_DELETE }, { L"del", VK_DELETE },
        { L"insert", VK_INSERT }, { L"ins", VK_INSERT },
        { L"home", VK_HOME }, { L"end", VK_END }, { L"pageup", VK_PRIOR },
        { L"pagedown", VK_NEXT }, { L"up", VK_UP }, { L"down", VK_DOWN },
        { L"left", VK_LEFT }, { L"right", VK_RIGHT },
        { L"printscreen", VK_SNAPSHOT }, { L"pause", VK_PAUSE },
        { L"plus", VK_ADD }, { L"minus", VK_SUBTRACT },
    };
    for (auto const& e : table)
    {
        if (_wcsicmp(name.c_str(), e.name) == 0) { return e.vk; }
    }
    return 0;
}

// 解析整个串，失败返回 false
inline bool parse_hotkey(std::wstring const& spec, UINT& mods, UINT& vk)
{
    mods = 0;
    vk = 0;
    std::vector<std::wstring> parts;
    std::wstring cur;
    for (wchar_t c : spec)
    {
        if (c == L'+')
        {
            if (!cur.empty()) { parts.push_back(cur); cur.clear(); }
        }
        else if (c != L' ')
        {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) { parts.push_back(cur); }
    if (parts.empty())
    {
        return false;
    }
    for (size_t i = 0; i + 1 < parts.size(); ++i)
    {
        UINT m = parse_modifier(parts[i]);
        if (m == 0)
        {
            return false;
        }
        mods |= m;
    }
    vk = parse_key(parts.back());
    return vk != 0;
}

// ---------------------------------------------------------------------------
// 热键管理器：一个线程 + 一个隐藏窗口，注册若干热键
// ---------------------------------------------------------------------------
class HotkeyManager
{
public:
    struct Binding
    {
        int id = 0;
        // 候选键位，按顺序试，第一个能注册上的就用。
        // 和 Python 版的行为保持一致（那边日志里能看到
        // 「Win+Shift+S unavailable, using Ctrl+Alt+S」）。
        std::vector<std::wstring> candidates;
        std::function<void()> action;
        // 实际注册成功的那个（bind 之后填）
        std::wstring actual;
    };

    ~HotkeyManager() { stop(); }

    // 起线程、建窗口。返回是否成功（建窗口成功即算，热键注册失败会在 start 后看到 registered 数）
    bool start()
    {
        if (thread_.joinable())
        {
            return true;
        }
        ready_ = false;
        thread_ = std::thread([this] { run(); });
        // 等窗口建好（最多 2 秒）
        for (int i = 0; i < 200 && !ready_; ++i)
        {
            ::Sleep(10);
        }
        return ready_;
    }

    void stop()
    {
        running_ = false;
        if (hwnd_)
        {
            ::PostMessageW(hwnd_, WM_CLOSE, 0, 0);
        }
        if (thread_.joinable())
        {
            thread_.join();
        }
        hwnd_ = nullptr;
    }

    // 注册一批。返回成功注册的数量。
    int bind(std::vector<Binding> const& items)
    {
        bindings_ = items;
        if (!hwnd_)
        {
            return 0;
        }
        // 让窗口线程去注册
        ::PostMessageW(hwnd_, WM_APP + 1, 0, 0);
        // 等它做完（注册很快，最多 500ms）
        for (int i = 0; i < 50; ++i)
        {
            if (registered_count_ > 0 || failed_all_)
            {
                break;
            }
            ::Sleep(10);
        }
        return registered_count_;
    }

    int registered_count() const { return registered_count_; }

    // 哪些注册失败了（候选全被占用）
    std::vector<std::wstring> const& failed() const { return failed_; }

    // 每个动作实际注册成的键位（可能和配置里的不同）
    std::vector<std::pair<std::wstring, std::wstring>> resolved() const
    {
        std::vector<std::pair<std::wstring, std::wstring>> out;
        for (auto const& b : bindings_)
        {
            if (!b.actual.empty() && !b.candidates.empty())
            {
                out.emplace_back(b.candidates.front(), b.actual);
            }
        }
        return out;
    }

private:
    static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        auto* self = reinterpret_cast<HotkeyManager*>(
            ::GetWindowLongPtrW(hwnd, GWLP_USERDATA));

        switch (msg)
        {
        case WM_CREATE:
        {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            ::SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                                reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return 0;
        }
        case WM_APP + 1:
            if (self) { self->do_register(); }
            return 0;
        case WM_HOTKEY:
            if (self) { self->dispatch(static_cast<int>(wp)); }
            return 0;
        case WM_CLOSE:
            ::DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            ::PostQuitMessage(0);
            return 0;
        default:
            return ::DefWindowProcW(hwnd, msg, wp, lp);
        }
    }

    void do_register()
    {
        registered_count_ = 0;
        failed_.clear();
        for (auto& b : bindings_)
        {
            b.actual.clear();
            bool ok = false;
            for (auto const& spec : b.candidates)
            {
                UINT mods = 0;
                UINT vk = 0;
                if (!parse_hotkey(spec, mods, vk))
                {
                    continue;
                }
                if (::RegisterHotKey(hwnd_, b.id, mods | MOD_NOREPEAT, vk))
                {
                    b.actual = spec;
                    ++registered_count_;
                    ok = true;
                    break;
                }
            }
            if (!ok)
            {
                // 全部候选都失败，把第一个记进 failed（用于界面提示）
                if (!b.candidates.empty())
                {
                    failed_.push_back(b.candidates.front());
                }
            }
        }
        failed_all_ = true;
    }

    void dispatch(int id)
    {
        for (auto& b : bindings_)
        {
            if (b.id == id && b.action)
            {
                b.action();
                return;
            }
        }
    }

    void run()
    {
        constexpr wchar_t const* kClass = L"WinSnipRecHotkeySink";
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = proc;
        wc.hInstance = ::GetModuleHandleW(nullptr);
        wc.lpszClassName = kClass;
        ::RegisterClassExW(&wc);   // 重复注册也返回 FALSE，忽略

        hwnd_ = ::CreateWindowExW(0, kClass, L"", 0, 0, 0, 0, 0,
                                  HWND_MESSAGE, nullptr,
                                  ::GetModuleHandleW(nullptr), this);
        if (!hwnd_)
        {
            ready_ = true;
            return;
        }
        ready_ = true;

        MSG msg{};
        while (running_ && ::GetMessageW(&msg, nullptr, 0, 0) > 0)
        {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }

        // 清掉所有热键
        for (auto const& b : bindings_)
        {
            ::UnregisterHotKey(hwnd_, b.id);
        }
    }

    std::thread thread_;
    HWND hwnd_ = nullptr;
    std::atomic<bool> ready_{ false };
    std::atomic<bool> running_{ true };
    std::atomic<int> registered_count_{ 0 };
    std::atomic<bool> failed_all_{ false };
    std::vector<Binding> bindings_;
    std::vector<std::wstring> failed_;
};

}  // namespace app
