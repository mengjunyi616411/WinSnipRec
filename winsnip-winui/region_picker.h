// region_picker.h —— 全屏框选层
//
// 用 Win32 原生窗口而不是 WinUI 的 Window：
//   · 要覆盖整个虚拟屏幕（含多显示器），WinUI 的 Window 很难跨屏铺满
//   · 要无边框、置顶、半透明，这些直接用扩展样式一句话搞定
//   · 鼠标坐标必须是物理像素，和 BitBlt 抓屏的坐标系一致
//
// 用法：
//   cap::Rect r;
//   if (app::pick_region(r)) { /* 用户选完了 */ }
//   else { /* 取消 */ }
//
// 内部跑一个嵌套消息循环（和 DialogBox 同理），期间 WinUI 的消息照常被泵到，
// 所以不会把主窗口冻住。
#pragma once

#include <windows.h>

#include <algorithm>
#include <string>

#include "capture.h"

namespace app
{

namespace detail
{

struct PickerState
{
    bool dragging = false;
    bool done = false;
    bool cancelled = false;
    POINT origin{};       // 屏幕物理坐标
    POINT current{};
    cap::Rect result{};
};


// 局部宏：GET_X_LPARAM 需要 windowsx.h，这里手写避免额外头文件
inline int get_x(LPARAM lp) { return static_cast<int>(static_cast<short>(LOWORD(lp))); }
inline int get_y(LPARAM lp) { return static_cast<int>(static_cast<short>(HIWORD(lp))); }

inline LRESULT CALLBACK picker_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* st = reinterpret_cast<PickerState*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg)
    {
    case WM_NCCREATE:
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                            reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return TRUE;
    }

    case WM_LBUTTONDOWN:
        if (st)
        {
            st->dragging = true;
            st->origin.x = get_x(lp);
            st->origin.y = get_y(lp);
            st->current = st->origin;
            ::SetCapture(hwnd);
            ::InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;

    case WM_MOUSEMOVE:
        if (st && st->dragging)
        {
            st->current.x = get_x(lp);
            st->current.y = get_y(lp);
            ::InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;

    case WM_LBUTTONUP:
        if (st && st->dragging)
        {
            st->dragging = false;
            ::ReleaseCapture();
            st->current.x = get_x(lp);
            st->current.y = get_y(lp);

            // 换算成"左上 + 宽高"，并过滤掉误触（拖动距离太小）
            int x1 = (std::min)(st->origin.x, st->current.x);
            int y1 = (std::min)(st->origin.y, st->current.y);
            int x2 = (std::max)(st->origin.x, st->current.x);
            int y2 = (std::max)(st->origin.y, st->current.y);
            if (x2 - x1 >= 4 && y2 - y1 >= 4)
            {
                st->result = cap::Rect{ x1, y1, x2 - x1, y2 - y1 };
                st->done = true;
                ::PostMessageW(hwnd, WM_CLOSE, 0, 0);
            }
            else
            {
                st->cancelled = true;
                ::PostMessageW(hwnd, WM_CLOSE, 0, 0);
            }
            ::InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;

    case WM_RBUTTONUP:
    case WM_MBUTTONUP:
        if (st)
        {
            st->cancelled = true;
            ::PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }
        return 0;

    case WM_KEYDOWN:
        if (st && (wp == VK_ESCAPE))
        {
            st->cancelled = true;
            ::PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }
        return 0;

    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = ::BeginPaint(hwnd, &ps);

        RECT rc{};
        ::GetClientRect(hwnd, &rc);

        // 整窗铺一层浅色，配合分层窗口的 alpha 形成"压暗"效果
        HBRUSH mask = ::CreateSolidBrush(RGB(18, 18, 18));
        ::FillRect(dc, &rc, mask);
        ::DeleteObject(mask);

        if (st && st->dragging)
        {
            int x1 = (std::min)(st->origin.x, st->current.x);
            int y1 = (std::min)(st->origin.y, st->current.y);
            int x2 = (std::max)(st->origin.x, st->current.x);
            int y2 = (std::max)(st->origin.y, st->current.y);

            // 选区内部提亮（挖空感）：用白色低透明度叠一层
            HBRUSH hole = ::CreateSolidBrush(RGB(60, 60, 60));
            RECT inner{ x1, y1, x2, y2 };
            ::FillRect(dc, &inner, hole);
            ::DeleteObject(hole);

            // 蓝色边框，2px
            HPEN pen = ::CreatePen(PS_SOLID, 2, RGB(0, 120, 215));
            HGDIOBJ oldPen = ::SelectObject(dc, pen);
            HGDIOBJ oldBrush = ::SelectObject(dc, ::GetStockObject(NULL_BRUSH));
            ::Rectangle(dc, x1, y1, x2, y2);
            ::SelectObject(dc, oldPen);
            ::SelectObject(dc, oldBrush);
            ::DeleteObject(pen);

            // 尺寸提示
            wchar_t label[64]{};
            swprintf_s(label, L"%d × %d", x2 - x1, y2 - y1);
            ::SetBkMode(dc, TRANSPARENT);
            ::SetTextColor(dc, RGB(255, 255, 255));
            ::TextOutW(dc, x1 + 6, (y1 > 24 ? y1 - 24 : y1 + 6), label,
                       static_cast<int>(wcslen(label)));
        }
        else if (st)
        {
            // 操作提示
            ::SetBkMode(dc, TRANSPARENT);
            ::SetTextColor(dc, RGB(230, 230, 230));
            wchar_t const* tip = L"拖拽选择区域  ·  Esc / 右键 取消";
            ::TextOutW(dc, 40, 40, tip, static_cast<int>(wcslen(tip)));
        }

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

// 显示框选层，阻塞到用户选完或取消。
// 成功时 out 里是屏幕物理坐标，返回 true。
inline bool pick_region(cap::Rect& out)
{
    constexpr wchar_t const* kClass = L"WinSnipRecRegionPicker";

    static bool registered = false;
    if (!registered)
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = detail::picker_proc;
        wc.hInstance = ::GetModuleHandleW(nullptr);
        wc.hCursor = ::LoadCursorW(nullptr, IDC_CROSS);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = kClass;
        if (!::RegisterClassExW(&wc))
        {
            return false;
        }
        registered = true;
    }

    static int vs_dx = 0;
    static int vs_dy = 0;
    auto vs = cap::virtual_screen_rect();
    vs_dx = vs.x;
    vs_dy = vs.y;
    if (vs.empty())
    {
        return false;
    }

    detail::PickerState state;

    HWND hwnd = ::CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        kClass, L"选择区域",
        WS_POPUP,
        vs.x, vs.y, vs.w, vs.h,
        nullptr, nullptr, ::GetModuleHandleW(nullptr), &state);
    if (!hwnd)
    {
        return false;
    }

    // 50% 的压暗
    ::SetLayeredWindowAttributes(hwnd, 0, 140, LWA_ALPHA);
    ::ShowWindow(hwnd, SW_SHOW);
    ::SetForegroundWindow(hwnd);
    ::SetFocus(hwnd);

    // 自动测试：设了 WINSNIPREC_PICK_AUTO="x1,y1,x2,y2" 时，
    // 用定时器模拟一次拖拽（仅用于自动化验证，正常使用不受影响）
    UINT_PTR timer = 0;
    {
        wchar_t autoSpec[64]{};
        if (::GetEnvironmentVariableW(L"WINSNIPREC_PICK_AUTO", autoSpec, 64) > 0)
        {
            int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
            if (swscanf_s(autoSpec, L"%d,%d,%d,%d", &x1, &y1, &x2, &y2) == 4)
            {
                auto* spec = new POINT[2]{ POINT{ x1, y1 }, POINT{ x2, y2 } };
                ::SetPropW(hwnd, L"autoSpec", reinterpret_cast<HANDLE>(spec));
                timer = ::SetTimer(hwnd, 1, 120, [](HWND h, UINT, UINT_PTR id, DWORD)
                {
                    ::KillTimer(h, id);
                    auto* sp = reinterpret_cast<POINT*>(::GetPropW(h, L"autoSpec"));
                    if (!sp) { return; }
                    LPARAM down = MAKELPARAM(sp[0].x - vs_dx, sp[0].y - vs_dy);
                    LPARAM move = MAKELPARAM(sp[1].x - vs_dx, sp[1].y - vs_dy);
                    ::SendMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, down);
                    ::SendMessageW(h, WM_MOUSEMOVE, MK_LBUTTON, move);
                    ::SendMessageW(h, WM_LBUTTONUP, 0, move);
                });
                printf("[picker] auto-drag %d,%d -> %d,%d\n", x1, y1, x2, y2);
                fflush(stdout);
            }
        }
    }

    // 嵌套消息循环：WinUI 的消息也会被泵到，主窗口不会冻住
    MSG msg{};
    while (::GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }

    if (state.done && !state.cancelled && !state.result.empty())
    {
        // 结果已经是屏幕物理坐标，直接给调用方
        out = state.result;
        return true;
    }
    return false;
}

}  // namespace app
