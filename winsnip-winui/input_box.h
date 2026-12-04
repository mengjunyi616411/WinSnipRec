// input_box.h —— 原生 Win32 单行输入框
//
// 为什么不用 ctl::TextBox：它的默认模板依赖 XamlControlsResources，
// unpackaged 纯代码 C++ 里加载不到，建出来十几秒后 0x80004005 崩
// （实测最小模式 level=6 就是它崩的）。
//
// 这里用 CreateWindowExW + EDIT 控件自己搭一个，纯 Win32，
// 和框选层（region_picker.h）是同一个思路。
#pragma once

#include <windows.h>

#include <string>

namespace app
{

namespace detail
{

struct InputState
{
    std::wstring title;
    std::wstring prompt;
    std::wstring value;
    bool done = false;
    bool cancelled = true;
    HWND edit = nullptr;
};

constexpr int kIdEdit = 1001;
constexpr int kIdOk = 1002;
constexpr int kIdCancel = 1003;
constexpr wchar_t const* kInputClass = L"WinSnipRecInputBox";
constexpr wchar_t const* kEditClass = L"EDIT";

inline LRESULT CALLBACK input_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* st = reinterpret_cast<InputState*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg)
    {
    case WM_NCCREATE:
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                            reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return TRUE;
    }

    case WM_CREATE:
    {
        if (!st)
        {
            return 0;
        }
        HINSTANCE inst = ::GetModuleHandleW(nullptr);
        HFONT font = static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT));

        // 提示文字
        HWND prompt = ::CreateWindowExW(0, L"STATIC", st->prompt.c_str(),
                                        WS_CHILD | WS_VISIBLE,
                                        16, 16, 380, 20, hwnd, nullptr, inst, nullptr);
        ::SendMessageW(prompt, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);

        // 输入框
        st->edit = ::CreateWindowExW(WS_EX_CLIENTEDGE, kEditClass, st->value.c_str(),
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                     16, 42, 380, 26, hwnd,
                                     reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdEdit)),
                                     inst, nullptr);
        ::SendMessageW(st->edit, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);

        // 按钮
        HWND ok = ::CreateWindowExW(0, L"BUTTON", L"确定",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                    232, 82, 78, 28, hwnd,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdOk)),
                                    inst, nullptr);
        ::SendMessageW(ok, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);

        HWND cancel = ::CreateWindowExW(0, L"BUTTON", L"取消",
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                        318, 82, 78, 28, hwnd,
                                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdCancel)),
                                        inst, nullptr);
        ::SendMessageW(cancel, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);

        ::SetFocus(st->edit);
        ::SendMessageW(st->edit, EM_SETSEL, 0, -1);
        return 0;
    }

    case WM_COMMAND:
    {
        int id = LOWORD(wp);
        int code = HIWORD(wp);
        if (id == kIdOk && (code == BN_CLICKED || code == 0))
        {
            if (st)
            {
                wchar_t buf[2048]{};
                ::GetWindowTextW(st->edit, buf, 2048);
                st->value = buf;
                st->done = true;
                st->cancelled = false;
            }
            ::PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }
        else if (id == kIdCancel && (code == BN_CLICKED || code == 0))
        {
            if (st)
            {
                st->done = true;
                st->cancelled = true;
            }
            ::PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }
        return 0;
    }

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
        {
            if (st) { st->done = true; st->cancelled = true; }
            ::PostMessageW(hwnd, WM_CLOSE, 0, 0);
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

}  // namespace detail

// 弹一个输入框。用户点「确定」返回 true，值写进 out。
inline bool input_box(std::wstring const& title, std::wstring const& prompt,
                      std::wstring& out)
{
    using namespace detail;

    static bool registered = false;
    if (!registered)
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = input_proc;
        wc.hInstance = ::GetModuleHandleW(nullptr);
        wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        wc.lpszClassName = kInputClass;
        if (!::RegisterClassExW(&wc))
        {
            return false;
        }
        registered = true;
    }

    InputState st;
    st.title = title;
    st.prompt = prompt;
    st.value = out;

    // 屏幕居中
    int w = 420;
    int h = 130;
    int sw = ::GetSystemMetrics(SM_CXSCREEN);
    int sh = ::GetSystemMetrics(SM_CYSCREEN);
    int x = (sw - w) / 2;
    int y = (sh - h) / 2;

    HWND hwnd = ::CreateWindowExW(
        WS_EX_DLGMODALFRAME | WS_EX_TOPMOST,
        kInputClass, title.c_str(),
        WS_CAPTION | WS_SYSMENU | WS_POPUP,
        x, y, w, h,
        nullptr, nullptr, ::GetModuleHandleW(nullptr), &st);
    if (!hwnd)
    {
        return false;
    }

    ::ShowWindow(hwnd, SW_SHOW);
    ::SetForegroundWindow(hwnd);

    MSG msg{};
    while (::GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        // 让回车也能确定（EDIT 里回车不会触发按钮）
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN
            && ::GetAncestor(msg.hwnd, GA_ROOT) == hwnd)
        {
            ::SendMessageW(hwnd, WM_COMMAND,
                           MAKEWPARAM(detail::kIdOk, BN_CLICKED), 0);
            continue;
        }
        if (!::IsDialogMessageW(hwnd, &msg))
        {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }
    }

    if (st.done && !st.cancelled)
    {
        out = st.value;
        return true;
    }
    return false;
}

}  // namespace app
