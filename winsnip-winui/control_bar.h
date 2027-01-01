// control_bar.h —— 录制控制条
//
// 照 Python 版 winsnip/ui/control_bar.py 的 RecordControlBar（452 行）：
//
//   预备模式（框选完还没开录）： [● 开始] 00:00:00  🎤  🔊  |  ✕
//   录制中：                     [●] 00:00:00  ‖  🎤  🔊  |  ✕  [■ 停止]
//
//   内边距 (10, 10, 12, 10)，间距 2
//   计时器 00:00:00，14px / 600 字重，高 32，最小宽 74
//   图标按钮 40×36
//   红点 16×32，700ms 一次明暗脉冲
//   分隔线高 22
//   窗口高 56（32 + 上下 padding），置顶 + 无边框 + 不抢焦点
//
// Win32 自绘窗口：按钮区域在 WM_LBUTTONDOWN 里按 x 坐标判断。
#pragma once

#include <windows.h>
#include <windowsx.h>

#include <functional>
#include <string>
#include <vector>

#include "capture.h"
#include "appearance.h"

namespace app
{

namespace detail
{
void ensure_bar_class();   // 定义在文件末尾
}

class ControlBar
{
public:
    struct Callbacks
    {
        std::function<void()> on_start;     // 预备模式下点「开始」
        std::function<void()> on_stop;      // 录制中点「停止」
        std::function<void(bool)> on_pause; // true = 暂停
        std::function<void()> on_discard;   // 取消并删除
        std::function<void(bool)> on_mic;
        std::function<void(bool)> on_sound;
    };

    struct State
    {
        bool preview = true;      // true = 预备模式
        bool paused = false;
        double elapsed = 0.0;
        bool mic_on = false;
        bool sound_on = false;
        bool pulse = true;
        Callbacks cb;

        // 布局算出来的命中区（每次 paint 后更新）
        RECT rMain{};
        RECT rPause{};
        RECT rMic{};
        RECT rSound{};
        RECT rDiscard{};

        HBRUSH bgBrush = nullptr;
        HWND hwnd = nullptr;
    };

    ~ControlBar() { destroy(); }

    // 显示控制条。region 是录制区域（屏幕坐标），控制条会摆在它下方或上方。
    bool show(cap::Rect region, bool preview, bool mic_on, bool sound_on,
              Callbacks cb)
    {
        detail::ensure_bar_class();
        destroy();

        auto st = std::make_shared<State>();
        st->preview = preview;
        st->mic_on = mic_on;
        st->sound_on = sound_on;
        st->cb = std::move(cb);
        st->bgBrush = ::CreateSolidBrush(app::appearance::overlay_colors().bar_bg);
        state_ = st;

        // 宽：预备模式 6 个部件，录制模式 8 个
        //   按钮 40*4 + 计时 74 + 红点 16 + 分隔 9 + padding 22 + spacing
        int width = preview ? 250 : 315;
        int height = 56;

        // 摆在选区下方；放不下就放上方
        int x = region.x + (region.w - width) / 2;
        int y = region.y + region.h + 12;
        if (y + height > ::GetSystemMetrics(SM_CYVIRTUALSCREEN) + ::GetSystemMetrics(SM_YVIRTUALSCREEN))
        {
            y = region.y - height - 12;
        }
        if (y < 0) { y = region.y + 12; }
        if (x < 0) { x = 0; }

        hwnd_ = ::CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            kClass, L"录制控制条", WS_POPUP,
            x, y, width, height,
            nullptr, nullptr, ::GetModuleHandleW(nullptr), st.get());
        if (!hwnd_)
        {
            return false;
        }
        st->hwnd = hwnd_;
        ::ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
        ::SetTimer(hwnd_, kTimerTick, 100, nullptr);
        return true;
    }

    // 从预备模式切到录制模式
    void set_recording()
    {
        if (!state_)
        {
            return;
        }
        state_->preview = false;
        resize_for_mode();
        ::InvalidateRect(hwnd_, nullptr, TRUE);
    }

    void set_paused(bool paused)
    {
        if (!state_)
        {
            return;
        }
        state_->paused = paused;
        ::InvalidateRect(hwnd_, nullptr, TRUE);
    }

    void set_mic(bool on)
    {
        if (!state_)
        {
            return;
        }
        state_->mic_on = on;
        ::InvalidateRect(hwnd_, nullptr, TRUE);
    }

    void set_sound(bool on)
    {
        if (!state_)
        {
            return;
        }
        state_->sound_on = on;
        ::InvalidateRect(hwnd_, nullptr, TRUE);
    }

    HWND hwnd() const { return hwnd_; }
    bool visible() const { return hwnd_ != nullptr && ::IsWindow(hwnd_); }

    void destroy()
    {
        if (hwnd_ && ::IsWindow(hwnd_))
        {
            auto* st = state_.get();
            state_ = nullptr;   // 防止 WM_DESTROY 里再访问
            ::KillTimer(hwnd_, kTimerTick);
            ::DestroyWindow(hwnd_);
            if (st && st->bgBrush)
            {
                ::DeleteObject(st->bgBrush);
            }
        }
        hwnd_ = nullptr;
    }

private:
    static constexpr wchar_t const* kClass = L"WinSnipRecControlBar";
    static constexpr UINT_PTR kTimerTick = 1;

    HWND hwnd_ = nullptr;
    std::shared_ptr<State> state_;

    void resize_for_mode()
    {
        if (!hwnd_ || !state_)
        {
            return;
        }
        RECT rc{};
        ::GetWindowRect(hwnd_, &rc);
        int width = state_->preview ? 250 : 315;
        ::SetWindowPos(hwnd_, HWND_TOPMOST, rc.left, rc.top, width, 56,
                       SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }

};

namespace detail
{

using BarState = ControlBar::State;

// --- 绘图辅助 ---
inline void fill_round(HDC dc, RECT const& rc, COLORREF color, int radius)
{
    HBRUSH br = ::CreateSolidBrush(color);
    HPEN oldPen = static_cast<HPEN>(::SelectObject(dc, ::GetStockObject(NULL_PEN)));
    HBRUSH oldBr = static_cast<HBRUSH>(::SelectObject(dc, br));
    ::RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
    ::SelectObject(dc, oldBr);
    ::SelectObject(dc, oldPen);
    ::DeleteObject(br);
}

inline void draw_icon(HDC dc, RECT const& rc, wchar_t const* glyph,
                      COLORREF color, int size = 16)
{
    HFONT f = ::CreateFontW(-size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                            L"Segoe Fluent Icons");
    HFONT old = static_cast<HFONT>(::SelectObject(dc, f));
    ::SetBkMode(dc, TRANSPARENT);
    ::SetTextColor(dc, color);
    RECT r = rc;
    ::DrawTextW(dc, glyph, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    ::SelectObject(dc, old);
    ::DeleteObject(f);
}

inline LRESULT CALLBACK bar_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* st = reinterpret_cast<BarState*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));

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
        if (!st) { return 0; }
        if (wp == 1)   // 100ms：计时 + 脉冲
        {
            if (!st->preview && !st->paused)
            {
                st->elapsed += 0.1;
            }
            // 700ms 一次脉冲
            static int tickCount = 0;
            if (++tickCount % 7 == 0)
            {
                st->pulse = !st->pulse;
            }
            ::InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = ::BeginPaint(hwnd, &ps);
        RECT rc{};
        ::GetClientRect(hwnd, &rc);
        const auto oc = app::appearance::overlay_colors();
        const int btnRadius = app::appearance::is_win10() ? 2 : 4;

        // 背景
        ::FillRect(dc, &rc, st && st->bgBrush ? st->bgBrush
                                               : (HBRUSH)::GetStockObject(BLACK_BRUSH));

        int x = 10;
        const int cy = 28;   // 垂直中心

        // ---- 红点（仅录制中）----
        if (st && !st->preview)
        {
            RECT dot{ x, cy - 5, x + 10, cy + 5 };
            fill_round(dc, dot, st->pulse ? oc.dot : oc.dot_dim, 10);
            st->rPause = { x + 16, 10, x + 16 + 40, 46 };
            x += 16;
        }

        // ---- 主按钮 ----
        {
            RECT btn{ x, 10, x + 76, 46 };
            if (st && st->preview)
            {
                fill_round(dc, btn, oc.accent, btnRadius);
                draw_icon(dc, btn, L"\uE768", oc.accent_fg, 14);   // Play
                st->rMain = btn;
                x += 80;
            }
            else
            {
                st->rMain = btn;   // 停止按钮在最后，位置下面算
                x += 0;
            }
        }

        // ---- 计时 ----
        {
            if (st)
            {
                wchar_t text[32]{};
                int total = static_cast<int>(st->elapsed);
                swprintf_s(text, L"%02d:%02d:%02d",
                           total / 3600, (total / 60) % 60, total % 60);
                int tx = (st->preview ? x : x + 20);
                RECT tr{ tx, 10, tx + 80, 46 };
                HFONT f = ::CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                        DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                                        L"Segoe UI");
                HFONT old = static_cast<HFONT>(::SelectObject(dc, f));
                ::SetBkMode(dc, TRANSPARENT);
                ::SetTextColor(dc, oc.text);
                ::DrawTextW(dc, text, -1, &tr,
                            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                ::SelectObject(dc, old);
                ::DeleteObject(f);
                x += 80;
            }
        }

        // ---- 暂停（仅录制中）----
        if (st && !st->preview)
        {
            RECT pb{ x, 10, x + 40, 46 };
            if (st->paused)
            {
                fill_round(dc, pb, oc.accent, btnRadius);
                draw_icon(dc, pb, L"\uE768", oc.accent_fg);   // Play
            }
            else
            {
                draw_icon(dc, pb, L"\uE769", oc.text);   // Pause
            }
            st->rPause = pb;
            x += 40;
        }

        // ---- 麦克风 ----
        if (st)
        {
            RECT mb{ x, 10, x + 40, 46 };
            draw_icon(dc, mb, st->mic_on ? L"\uE720" : L"\uE720",
                      st->mic_on ? oc.text : oc.text_disabled);
            if (!st->mic_on)
            {
                // 斜杠表示关
                HPEN pen = ::CreatePen(PS_SOLID, 1, oc.text_disabled);
                HPEN oldPen = static_cast<HPEN>(::SelectObject(dc, pen));
                ::MoveToEx(dc, mb.left + 12, mb.top + 12, nullptr);
                ::LineTo(dc, mb.right - 12, mb.bottom - 12);
                ::SelectObject(dc, oldPen);
                ::DeleteObject(pen);
            }
            st->rMic = mb;
            x += 40;

            // ---- 系统声音 ----
            RECT sb{ x, 10, x + 40, 46 };
            draw_icon(dc, sb, st->sound_on ? L"\uE767" : L"\uE74F",
                      st->sound_on ? oc.text : oc.text_disabled);
            st->rSound = sb;
            x += 40;
        }

        // ---- 分隔线 ----
        {
            HPEN pen = ::CreatePen(PS_SOLID, 1, oc.separator);
            HPEN oldPen = static_cast<HPEN>(::SelectObject(dc, pen));
            ::MoveToEx(dc, x + 4, 17, nullptr);
            ::LineTo(dc, x + 4, 39);
            ::SelectObject(dc, oldPen);
            ::DeleteObject(pen);
            x += 9;
        }

        // ---- 丢弃 ----
        if (st)
        {
            RECT cb{ x, 10, x + 40, 46 };
            draw_icon(dc, cb, L"\uE711", oc.text);   // Cancel
            st->rDiscard = cb;
            x += 40;
        }

        // ---- 停止（仅录制中）----
        if (st && !st->preview)
        {
            RECT btn{ x, 10, x + 76, 46 };
            fill_round(dc, btn, oc.danger, btnRadius);
            draw_icon(dc, btn, L"\uE71A", oc.danger_fg, 14);   // Stop
            st->rMain = btn;
        }

        ::EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_LBUTTONDOWN:
    {
        if (!st) { return 0; }
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        auto in = [&](RECT const& r)
        {
            return pt.x >= r.left && pt.x < r.right && pt.y >= r.top && pt.y < r.bottom;
        };

        if (in(st->rMain) && st->cb.on_start && st->preview) { st->cb.on_start(); }
        else if (in(st->rMain) && st->cb.on_stop && !st->preview) { st->cb.on_stop(); }
        else if (in(st->rPause) && st->cb.on_pause)
        {
            st->paused = !st->paused;
            st->cb.on_pause(st->paused);
            ::InvalidateRect(hwnd, nullptr, TRUE);
        }
        else if (in(st->rMic) && st->cb.on_mic)
        {
            st->mic_on = !st->mic_on;
            st->cb.on_mic(st->mic_on);
            ::InvalidateRect(hwnd, nullptr, TRUE);
        }
        else if (in(st->rSound) && st->cb.on_sound)
        {
            st->sound_on = !st->sound_on;
            st->cb.on_sound(st->sound_on);
            ::InvalidateRect(hwnd, nullptr, TRUE);
        }
        else if (in(st->rDiscard) && st->cb.on_discard)
        {
            st->cb.on_discard();
        }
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

inline void ensure_bar_class()
{
    static bool registered = false;
    if (registered)
    {
        return;
    }
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = bar_proc;
    wc.hInstance = ::GetModuleHandleW(nullptr);
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"WinSnipRecControlBar";
    if (::RegisterClassExW(&wc))
    {
        registered = true;
    }
}

}  // namespace detail

}  // namespace app
