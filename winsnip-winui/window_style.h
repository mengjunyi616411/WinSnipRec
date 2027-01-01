// window_style.h —— 窗口级界面风格（DWM 圆角 / 直角）
#pragma once

#include <windows.h>

#include <winrt/Microsoft.UI.Xaml.h>

#include "appearance.h"
#include "popup_menu.h"

namespace app
{

// Win11 风格：DWM 给窗口加 8px 圆角；
// Win10 风格：明确要求直角（DWMWCP_DONOTROUND），否则在 Win11 系统上仍是圆角。
inline void apply_round_corners(winrt::Microsoft::UI::Xaml::Window const& w)
{
    HWND hwnd = hwnd_of(w);
    if (!hwnd)
    {
        return;
    }
    // DWMWA_WINDOW_CORNER_PREFERENCE = 33
    // DWMWCP_DONOTROUND = 1, DWMWCP_ROUND = 2
    constexpr DWORD kCornerPreference = 33;
    int value = appearance::is_win10() ? 1 : 2;
    auto dwm = ::LoadLibraryW(L"dwmapi.dll");
    if (!dwm)
    {
        return;
    }
    using PfnSet = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    auto fn = reinterpret_cast<PfnSet>(::GetProcAddress(dwm, "DwmSetWindowAttribute"));
    if (fn)
    {
        fn(hwnd, kCornerPreference, &value, sizeof(value));
    }
}

}  // namespace app
