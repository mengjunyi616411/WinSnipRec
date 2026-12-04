// tray.h —— 系统托盘图标
//
// Shell_NotifyIcon + 一个消息专用窗口。同样独立于 WinUI 的窗口线程，
// 避免和 XAML 的消息处理互相干扰。
//
// 菜单项（和 Python 版的托盘一致）：
//   显示主窗口 / 新建截图 / 开始录屏 / 暂停 / 停止 / 退出
#pragma once

#include <windows.h>
#include <shellapi.h>

#include <atomic>
#include <functional>
#include <string>
#include <thread>

namespace app
{

class TrayIcon
{
public:
    struct Callbacks
    {
        std::function<void()> on_show;
        std::function<void()> on_capture;
        std::function<void()> on_record;
        std::function<void()> on_pause;
        std::function<void()> on_stop;
        std::function<void()> on_quit;
    };

    ~TrayIcon() { stop(); }

    bool start(std::wstring const& tooltip)
    {
        if (thread_.joinable())
        {
            return true;
        }
        tooltip_ = tooltip;
        ready_ = false;
        thread_ = std::thread([this] { run(); });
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

    void set_callbacks(Callbacks cb) { cb_ = std::move(cb); }

    // 托盘气泡提示
    void notify(std::wstring const& title, std::wstring const& text)
    {
        if (!hwnd_)
        {
            return;
        }
        NOTIFYICONDATAW nid = base_nid();
        nid.uFlags = NIF_INFO;
        nid.dwInfoFlags = NIIF_INFO;
        wcsncpy_s(nid.szInfoTitle, title.c_str(), _TRUNCATE);
        wcsncpy_s(nid.szInfo, text.c_str(), _TRUNCATE);
        ::Shell_NotifyIconW(NIM_MODIFY, &nid);
    }

private:
    static constexpr UINT kTrayMsg = WM_APP + 100;
    static constexpr UINT kMenuShow = 1;
    static constexpr UINT kMenuCapture = 2;
    static constexpr UINT kMenuRecord = 3;
    static constexpr UINT kMenuPause = 4;
    static constexpr UINT kMenuStop = 5;
    static constexpr UINT kMenuQuit = 6;

    NOTIFYICONDATAW base_nid() const
    {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd_;
        nid.uID = 1;
        return nid;
    }

    static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        auto* self = reinterpret_cast<TrayIcon*>(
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
        case kTrayMsg:
            if (self)
            {
                self->on_tray(lp);
            }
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

    void on_tray(LPARAM event)
    {
        switch (LOWORD(event))
        {
        case WM_LBUTTONUP:
        case WM_LBUTTONDBLCLK:
            if (cb_.on_show) { cb_.on_show(); }
            break;
        case WM_RBUTTONUP:
        case WM_CONTEXTMENU:
            show_menu();
            break;
        default:
            break;
        }
    }

    void show_menu()
    {
        HMENU menu = ::CreatePopupMenu();
        if (!menu)
        {
            return;
        }
        ::AppendMenuW(menu, MF_STRING, kMenuShow, L"显示主窗口");
        ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(menu, MF_STRING, kMenuCapture, L"新建截图");
        ::AppendMenuW(menu, MF_STRING, kMenuRecord, L"开始录屏");
        ::AppendMenuW(menu, MF_STRING, kMenuPause, L"暂停 / 继续");
        ::AppendMenuW(menu, MF_STRING, kMenuStop, L"停止");
        ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(menu, MF_STRING, kMenuQuit, L"退出");

        POINT pt{};
        ::GetCursorPos(&pt);
        // 菜单要能被取消 —— 不设焦点会让菜单关不掉
        ::SetForegroundWindow(hwnd_);
        UINT cmd = ::TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                    pt.x, pt.y, 0, hwnd_, nullptr);
        ::PostMessageW(hwnd_, WM_NULL, 0, 0);
        ::DestroyMenu(menu);

        switch (cmd)
        {
        case kMenuShow: if (cb_.on_show) { cb_.on_show(); } break;
        case kMenuCapture: if (cb_.on_capture) { cb_.on_capture(); } break;
        case kMenuRecord: if (cb_.on_record) { cb_.on_record(); } break;
        case kMenuPause: if (cb_.on_pause) { cb_.on_pause(); } break;
        case kMenuStop: if (cb_.on_stop) { cb_.on_stop(); } break;
        case kMenuQuit: if (cb_.on_quit) { cb_.on_quit(); } break;
        default: break;
        }
    }

    void run()
    {
        constexpr wchar_t const* kClass = L"WinSnipRecTraySink";
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = proc;
        wc.hInstance = ::GetModuleHandleW(nullptr);
        wc.lpszClassName = kClass;
        ::RegisterClassExW(&wc);

        hwnd_ = ::CreateWindowExW(0, kClass, L"", 0, 0, 0, 0, 0,
                                  HWND_MESSAGE, nullptr,
                                  ::GetModuleHandleW(nullptr), this);
        if (!hwnd_)
        {
            ready_ = true;
            return;
        }

        NOTIFYICONDATAW nid = base_nid();
        nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        nid.uCallbackMessage = kTrayMsg;
        // 用系统默认图标；以后换成应用自己的 .ico
        nid.hIcon = ::LoadIconW(nullptr, IDI_APPLICATION);
        wcsncpy_s(nid.szTip, tooltip_.c_str(), _TRUNCATE);
        bool added = ::Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;

        ready_ = true;

        MSG msg{};
        while (running_ && ::GetMessageW(&msg, nullptr, 0, 0) > 0)
        {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }

        if (added)
        {
            NOTIFYICONDATAW del = base_nid();
            ::Shell_NotifyIconW(NIM_DELETE, &del);
        }
    }

    std::thread thread_;
    HWND hwnd_ = nullptr;
    std::atomic<bool> ready_{ false };
    std::atomic<bool> running_{ true };
    std::wstring tooltip_ = L"WinSnipRec";
    Callbacks cb_;
};

}  // namespace app
