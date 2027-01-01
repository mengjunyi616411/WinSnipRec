// countdown.h —— 录制前的倒计时
//
// 照 Python 版 winsnip/ui/control_bar.py 的 CountdownOverlay：
//   正方形卡片，边长 = min(220, max(140, min(region.w, region.h) / 2))
//   居中在选区中央
//   每秒减 1，归零后关闭
//   字号 = 卡片高度 * 0.42，600 字重，居中
//
// 用 Win32 窗口（和 region_picker 同一个思路）：置顶、无边框、不抢焦点。
#pragma once

#include <windows.h>

#include <algorithm>
#include <functional>
#include <string>

#include "capture.h"
#include "appearance.h"
#include "theme.h"

namespace app
{

namespace detail
{

struct CountdownState
{
    int value = 3;
    int size = 200;
    std::function<void()> on_finished;
    bool finished = false;
};

constexpr wchar_t const* kCountdownClass = L"WinSnipRecCountdown";

inline LRESULT CALLBACK countdown_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* st = reinterpret_cast<CountdownState*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg)
    {
    case WM_NCCREATE:
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                            reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return TRUE;
    }

    case WM_TIMER:
    {
        if (!st)
        {
            return 0;
        }
        st->value -= 1;
        if (st->value <= 0)
        {
            ::KillTimer(hwnd, 1);
            st->finished = true;
            ::PostMessageW(hwnd, WM_CLOSE, 0, 0);
            return 0;
        }
        ::InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = ::BeginPaint(hwnd, &ps);
        RECT rc{};
        ::GetClientRect(hwnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        const auto oc = app::appearance::overlay_colors();

        // 圆形底（跟随当前明暗主题；对应 Python 版那张 80% 压暗的卡片）
        HBRUSH bg = ::CreateSolidBrush(oc.countdown_bg);
        HBRUSH oldBrush = static_cast<HBRUSH>(::SelectObject(dc, bg));
        HPEN oldPen = static_cast<HPEN>(::SelectObject(dc, ::GetStockObject(NULL_PEN)));
        ::Ellipse(dc, 0, 0, w, h);
        ::SelectObject(dc, oldBrush);
        ::SelectObject(dc, oldPen);
        ::DeleteObject(bg);

        // 数字
        int fontH = static_cast<int>((h < w ? h : w) * 0.42);
        HFONT font = ::CreateFontW(
            -fontH, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        HFONT oldFont = static_cast<HFONT>(::SelectObject(dc, font));

        wchar_t text[16]{};
        swprintf_s(text, L"%d", st ? (st->value > 0 ? st->value : 0) : 0);
        ::SetBkMode(dc, TRANSPARENT);
        ::SetTextColor(dc, oc.text);
        ::DrawTextW(dc, text, -1, &rc,
                    DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        ::SelectObject(dc, oldFont);
        ::DeleteObject(font);
        ::EndPaint(hwnd, &ps);
        return 0;
    }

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

// 在 region 中央显示倒计时。阻塞到倒计时结束（seconds <= 0 时直接返回）。
// region 是屏幕物理像素坐标。
inline void run_countdown(cap::Rect const& region, int seconds)
{
    if (seconds <= 0)
    {
        return;
    }

    using namespace detail;

    static bool registered = false;
    if (!registered)
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = countdown_proc;
        wc.hInstance = ::GetModuleHandleW(nullptr);
        wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = kCountdownClass;
        if (!::RegisterClassExW(&wc))
        {
            return;
        }
        registered = true;
    }

    // 边长照 Python 版：min(220, max(140, min(w,h)/2))
    int shortSide = (region.w < region.h ? region.w : region.h);
    int size = (std::min)(220, (std::max)(140, shortSide / 2));

    CountdownState st;
    st.value = seconds;
    st.size = size;

    int cx = region.x + region.w / 2;
    int cy = region.y + region.h / 2;

    HWND hwnd = ::CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kCountdownClass, L"倒计时",
        WS_POPUP,
        cx - size / 2, cy - size / 2, size, size,
        nullptr, nullptr, ::GetModuleHandleW(nullptr), &st);
    if (!hwnd)
    {
        return;
    }

    // 轻微半透明，能透出下面正在录的内容
    ::SetLayeredWindowAttributes(hwnd, 0, 235, LWA_ALPHA);
    ::ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    ::SetTimer(hwnd, 1, 1000, nullptr);

    MSG msg{};
    while (::GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }
}

}  // namespace app
