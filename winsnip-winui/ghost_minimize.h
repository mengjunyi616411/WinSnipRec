// ghost_minimize.h —— 幽灵最小化动画
//
// 照 Python 版 winsnip/anim.py 的 minimize_window_animated / _MinimizeGhost：
//
//   真窗口**立即**最小化，动效由一个快照幽灵提供
//   （实时缩放窗口本身会每帧重排内容，看起来完全不像系统动画）
//
//   420ms
//   目标：宽度 max(90, w*0.34)，高度 max(70, h*0.34)
//         水平居中于原窗口，垂直贴在任务栏上方 6px
//   缓动：decelerate
//
// 实现：抓窗口快照 -> 建分层窗口盖在原位 -> SetTimer(16ms) 逐帧缩放移动 ->
//       进度到 1 时销毁幽灵。
#pragma once

#include <windows.h>

#include <cmath>
#include <memory>
#include <vector>

namespace app
{

namespace detail
{

inline double ease_out_cubic(double t)
{
    double f = 1.0 - t;
    return 1.0 - f * f * f;
}

struct GhostState
{
    HWND hwnd = nullptr;
    HDC srcDC = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ oldBmp = nullptr;

    // 起点 / 终点（屏幕坐标）
    RECT from{};
    RECT to{};

    DWORD startTick = 0;
    UINT duration = 420;

    // 每帧记录当前几何（下一次 MoveWindow 用）
    int lastX = 0;
    int lastY = 0;
    int lastW = 0;
    int lastH = 0;
};

inline LRESULT CALLBACK ghost_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* st = reinterpret_cast<GhostState*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));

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
        DWORD elapsed = ::GetTickCount() - st->startTick;
        double t = static_cast<double>(elapsed) / static_cast<double>(st->duration);
        if (t > 1.0) { t = 1.0; }
        double e = ease_out_cubic(t);

        auto lerp = [e](int a, int b)
        {
            return a + static_cast<int>((b - a) * e);
        };
        int x = lerp(st->from.left, st->to.left);
        int y = lerp(st->from.top, st->to.top);
        int w = lerp(st->from.right - st->from.left, st->to.right - st->to.left);
        int h = lerp(st->from.bottom - st->from.top, st->to.bottom - st->to.top);
        if (w < 1) { w = 1; }
        if (h < 1) { h = 1; }

        ::MoveWindow(hwnd, x, y, w, h, FALSE);

        // 同时随时间变透明（最后 40% 进度内淡出）
        if (t > 0.6)
        {
            int alpha = static_cast<int>(255 * (1.0 - (t - 0.6) / 0.4));
            if (alpha < 0) { alpha = 0; }
            ::SetLayeredWindowAttributes(hwnd, 0, static_cast<BYTE>(alpha), LWA_ALPHA);
        }

        if (t >= 1.0)
        {
            ::KillTimer(hwnd, 1);
            ::PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }
        return 0;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = ::BeginPaint(hwnd, &ps);
        if (st && st->srcDC)
        {
            RECT rc{};
            ::GetClientRect(hwnd, &rc);
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;
            int sw = st->from.right - st->from.left;
            int sh = st->from.bottom - st->from.top;
            ::SetStretchBltMode(dc, HALFTONE);
            ::SetBrushOrgEx(dc, 0, 0, nullptr);
            ::StretchBlt(dc, 0, 0, w, h, st->srcDC, 0, 0, sw, sh, SRCCOPY);
        }
        ::EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_CLOSE:
        ::DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        return 0;

    default:
        return ::DefWindowProcW(hwnd, msg, wp, lp);
    }
}

inline void ensure_ghost_class()
{
    static bool registered = false;
    if (registered)
    {
        return;
    }
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = ghost_proc;
    wc.hInstance = ::GetModuleHandleW(nullptr);
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"WinSnipRecGhost";
    if (::RegisterClassExW(&wc))
    {
        registered = true;
    }
}

}  // namespace detail

// 对一个顶层窗口播放最小化动画，然后真的最小化它。
// hwnd 是要最小化的窗口。
inline void minimize_with_ghost(HWND hwnd, UINT duration = 420)
{
    if (!hwnd || !::IsWindow(hwnd))
    {
        return;
    }

    RECT wr{};
    ::GetWindowRect(hwnd, &wr);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;
    if (w <= 0 || h <= 0)
    {
        ::ShowWindow(hwnd, SW_MINIMIZE);
        return;
    }

    // 1) 抓窗口快照到内存 DC
    HDC screen = ::GetDC(nullptr);
    HDC mem = ::CreateCompatibleDC(screen);
    HBITMAP bmp = ::CreateCompatibleBitmap(screen, w, h);
    HGDIOBJ old = ::SelectObject(mem, bmp);
    // 从屏幕上直接 BitBlt（PrintWindow 对 WinUI 窗口常常返回空白）
    ::BitBlt(mem, 0, 0, w, h, screen, wr.left, wr.top, SRCCOPY);
    ::ReleaseDC(nullptr, screen);

    // 2) 算目标位置（照 Python 版 minimize_target）
    double scale = 0.34;
    int tw = static_cast<int>(w * scale);
    int th = static_cast<int>(h * scale);
    if (tw < 90) { tw = 90; }
    if (th < 70) { th = 70; }

    // 工作区（排除任务栏）
    RECT work{};
    ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int centreX = wr.left + w / 2;
    int tx = centreX - tw / 2;
    if (tx < work.left + 6) { tx = work.left + 6; }
    if (tx > work.right - tw - 6) { tx = work.right - tw - 6; }
    int ty = work.bottom - th - 6;

    // 3) 真窗口立即最小化（动效全交给幽灵）
    ::ShowWindow(hwnd, SW_MINIMIZE);

    // 4) 建幽灵窗口
    detail::ensure_ghost_class();

    auto st = std::make_shared<detail::GhostState>();
    st->srcDC = mem;
    st->bmp = bmp;
    st->oldBmp = old;
    st->from = wr;
    st->to = RECT{ tx, ty, tx + tw, ty + th };
    st->duration = duration;
    st->startTick = ::GetTickCount();
    st->lastX = wr.left;
    st->lastY = wr.top;
    st->lastW = w;
    st->lastH = h;

    HWND ghost = ::CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"WinSnipRecGhost", L"", WS_POPUP,
        wr.left, wr.top, w, h,
        nullptr, nullptr, ::GetModuleHandleW(nullptr), st.get());
    if (!ghost)
    {
        ::SelectObject(mem, old);
        ::DeleteObject(bmp);
        ::DeleteDC(mem);
        return;
    }
    st->hwnd = ghost;

    // 幽灵的生命周期交给一个静态容器（进程退出前不清，量很小）
    static std::vector<std::shared_ptr<detail::GhostState>> keep;
    keep.push_back(st);

    ::SetLayeredWindowAttributes(ghost, 0, 255, LWA_ALPHA);
    ::ShowWindow(ghost, SW_SHOWNOACTIVATE);
    ::SetTimer(ghost, 1, 16, nullptr);

    // 幽灵自己跑消息循环（最小化调用通常来自 UI 线程，这里不能阻塞太久）
    // 用 SetTimer 驱动，靠外层消息循环转 —— 所以这里立刻返回。
}

}  // namespace app
