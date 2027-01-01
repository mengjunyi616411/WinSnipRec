// toast.h —— 右下角通知
//
// 照 Python 版 winsnip/ui/widgets.py 的 Toast（87 行）：
//   360×76 卡片
//   左边 24×24 图标，右边标题（14px/600）+ 消息（12px）
//   内边距 14，间距 12
//   3200ms 自动消失
//   置顶 + 无边框 + 不抢焦点
//
// Win32 自绘窗口，和 control_bar / countdown 同一套做法。
#pragma once

#include <windows.h>

#include <memory>
#include <string>
#include <vector>

#include "appearance.h"

namespace app
{

namespace detail
{

struct ToastState
{
    std::wstring title;
    std::wstring message;
    std::wstring glyph;      // Segoe Fluent Icons 码位
    HBRUSH bg = nullptr;
};

constexpr wchar_t const* kToastClass = L"WinSnipRecToast";

inline LRESULT CALLBACK toast_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* st = reinterpret_cast<ToastState*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg)
    {
    case WM_NCCREATE:
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                            reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return TRUE;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = ::BeginPaint(hwnd, &ps);
        RECT rc{};
        ::GetClientRect(hwnd, &rc);
        const auto oc = app::appearance::overlay_colors();

        // 圆角深色底
        HBRUSH bg = st && st->bg ? st->bg : ::CreateSolidBrush(oc.toast_bg);
        HPEN oldPen = static_cast<HPEN>(::SelectObject(dc, ::GetStockObject(NULL_PEN)));
        HBRUSH oldBr = static_cast<HBRUSH>(::SelectObject(dc, bg));
        ::RoundRect(dc, 0, 0, rc.right, rc.bottom, 8, 8);
        ::SelectObject(dc, oldBr);
        ::SelectObject(dc, oldPen);
        if (!st || !st->bg)
        {
            ::DeleteObject(bg);
        }

        // 图标
        if (st && !st->glyph.empty())
        {
            HFONT iconFont = ::CreateFontW(
                -20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                L"Segoe Fluent Icons");
            HFONT oldF = static_cast<HFONT>(::SelectObject(dc, iconFont));
            ::SetBkMode(dc, TRANSPARENT);
            ::SetTextColor(dc, oc.accent);
            RECT ir{ 14, 14, 14 + 24, 14 + 24 };
            ::DrawTextW(dc, st->glyph.c_str(), -1, &ir,
                        DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            ::SelectObject(dc, oldF);
            ::DeleteObject(iconFont);
        }

        int textX = 50;
        int textW = rc.right - textX - 14;

        // 标题
        if (st && !st->title.empty())
        {
            HFONT f = ::CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                    DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                    CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                                    L"Microsoft YaHei UI");
            HFONT oldF = static_cast<HFONT>(::SelectObject(dc, f));
            ::SetBkMode(dc, TRANSPARENT);
            ::SetTextColor(dc, oc.text);
            RECT tr{ textX, 14, textX + textW, 40 };
            ::DrawTextW(dc, st->title.c_str(), -1, &tr,
                        DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            ::SelectObject(dc, oldF);
            ::DeleteObject(f);
        }

        // 消息（自动换行）
        if (st && !st->message.empty())
        {
            HFONT f = ::CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                    DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                    CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                                    L"Microsoft YaHei UI");
            HFONT oldF = static_cast<HFONT>(::SelectObject(dc, f));
            ::SetBkMode(dc, TRANSPARENT);
            ::SetTextColor(dc, oc.text_secondary);
            RECT mr{ textX, 38, textX + textW, rc.bottom - 12 };
            ::DrawTextW(dc, st->message.c_str(), -1, &mr,
                        DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
            ::SelectObject(dc, oldF);
            ::DeleteObject(f);
        }

        ::EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_LBUTTONDOWN:
        // 点一下就关
        ::DestroyWindow(hwnd);
        return 0;

    case WM_TIMER:
        ::KillTimer(hwnd, 1);
        ::DestroyWindow(hwnd);
        return 0;

    case WM_CLOSE:
        ::DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
    {
        if (st && st->bg)
        {
            ::DeleteObject(st->bg);
        }
        // 释放挂在窗口属性上的 shared_ptr
        static constexpr wchar_t const* kStateProp = L"WinSnipRecToastState";
        auto* holder = reinterpret_cast<std::shared_ptr<ToastState>*>(
            ::GetPropW(hwnd, kStateProp));
        if (holder)
        {
            ::RemovePropW(hwnd, kStateProp);
            delete holder;
        }
        return 0;
    }

    default:
        return ::DefWindowProcW(hwnd, msg, wp, lp);
    }
}

inline void ensure_toast_class()
{
    static bool registered = false;
    if (registered)
    {
        return;
    }
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = toast_proc;
    wc.hInstance = ::GetModuleHandleW(nullptr);
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kToastClass;
    if (::RegisterClassExW(&wc))
    {
        registered = true;
    }
}

}  // namespace detail

// 弹一个 Toast。
//   title     主标题
//   message   副消息（可为空）
//   glyph     Segoe Fluent Icons 码位；缺省用对勾
//   duration  自动消失的毫秒数（Python 版 3200）
inline void show_toast(std::wstring const& title,
                       std::wstring const& message = L"",
                       std::wstring const& glyph = L"\uE73E",
                       UINT duration = 3200)
{
    using namespace detail;
    ensure_toast_class();

    auto st = std::make_shared<ToastState>();
    st->title = title;
    st->message = message;
    st->glyph = glyph;
    st->bg = ::CreateSolidBrush(app::appearance::overlay_colors().toast_bg);

    // 屏幕右下角，距边 24px，多个 Toast 往上叠
    static int stack = 0;
    int screenW = ::GetSystemMetrics(SM_CXSCREEN);
    int screenH = ::GetSystemMetrics(SM_CYSCREEN);
    int w = 360;
    int h = 76;
    int x = screenW - w - 24;
    int y = screenH - h - 24 - stack * (h + 8);
    if (y < 0)
    {
        y = 24;
    }
    ++stack;

    HWND hwnd = ::CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kToastClass, title.c_str(), WS_POPUP,
        x, y, w, h,
        nullptr, nullptr, ::GetModuleHandleW(nullptr), st.get());
    if (!hwnd)
    {
        --stack;
        return;
    }

    // 把 state 的生命周期绑到窗口上：用 SetPropW 让窗口销毁时释放。
    // 原来用静态 vector 持有 + 定期 clear，但 clear 会让正在显示的 Toast
    // 拿到悬空指针（WM_PAINT 里访问 st）。改成窗口自己管。
    static constexpr wchar_t const* kStateProp = L"WinSnipRecToastState";
    auto* raw = new std::shared_ptr<ToastState>(st);
    ::SetPropW(hwnd, kStateProp, reinterpret_cast<HANDLE>(raw));

    ::ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    ::SetTimer(hwnd, 1, duration, nullptr);
}

}  // namespace app
