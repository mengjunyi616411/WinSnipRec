// popup_menu.h —— 原生弹出菜单
//
// 命令栏的「形状」「音频」「更多」三个按钮都用它。
// 用 CreatePopupMenu + TrackPopupMenu，纯 Win32 —— 不碰 WinUI 的 MenuFlyout
// （那也要 XamlControlsResources）。
//
// 菜单项要能被勾选（当前选中的形状/音频设备要打勾），所以支持 checked。
#pragma once

#include <windows.h>

#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.Xaml.h>

#include <functional>
#include <string>
#include <vector>

namespace app
{

struct MenuItem
{
    int id = 0;
    std::wstring label;
    bool checked = false;
    bool separator = false;      // true 时只画一条分隔线，忽略其它字段
    bool enabled = true;
};

// 在指定 HWND 上弹出菜单，返回被点中的 id（取消返回 0）。
// x / y 是**屏幕坐标**。传 (0,0) 很危险 —— 菜单会跑到屏幕左上角，
// 鼠标在附近一松手就被当成选中（实测踩过：误选了「退出」，窗口直接没了）。
inline int show_popup_menu(HWND owner, int screen_x, int screen_y,
                           std::vector<MenuItem> const& items)
{
    HMENU menu = ::CreatePopupMenu();
    if (!menu)
    {
        return 0;
    }

    for (auto const& it : items)
    {
        if (it.separator)
        {
            ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            continue;
        }
        UINT flags = MF_STRING;
        if (!it.enabled) { flags |= MF_GRAYED; }
        if (it.checked) { flags |= MF_CHECKED; }
        ::AppendMenuW(menu, flags, static_cast<UINT_PTR>(it.id), it.label.c_str());
    }

    // 不设前台窗口的话，菜单在别处点击时不会关闭
    ::SetForegroundWindow(owner);
    UINT cmd = ::TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_LEFTALIGN
                                         | TPM_NOANIMATION,
                                screen_x, screen_y, 0, owner, nullptr);
    ::PostMessageW(owner, WM_NULL, 0, 0);
    ::DestroyMenu(menu);
    return static_cast<int>(cmd);
}

// 从一个 WinUI Window 拿底层 HWND。
//
// 注意：AppWindow.Id().Value 不是 HWND —— 它是个抽象 WindowId。
// 拿错的话 TrackPopupMenu 会在屏幕左上角弹出，鼠标随便一点就误触菜单项
// （实测过：窗口标题莫名其妙变成「设置」）。
// 正确做法是走 Microsoft::UI::GetWindowFromWindowId（Interop 里那层转发）。
inline HWND hwnd_of(winrt::Microsoft::UI::Xaml::Window const& window)
{
    if (!window)
    {
        return nullptr;
    }
    auto aw = window.AppWindow();
    if (!aw)
    {
        return nullptr;
    }

    // 不 include <Microsoft.UI.Interop.h> —— 那个头又去 include <Microsoft.UI.h>，
    // 而后者不在 include 路径里。这里直接拿它内部用的那个导出函数，
    // 逻辑一模一样，少一层依赖。
    //
    // 这些 Windowing_* 函数在 Microsoft.Internal.FrameworkUdk.dll 里
    // （见 Interop.h 的 EnsureInteropImplLoaded），第三方不能直接链它，只能
    // GetProcAddress。导出名是 Windowing_GetWindowFromWindowId。
    // 注意：unpackaged 应用要等 MddBootstrapInitialize 之后才拿得到。
    // WindowId 在 ABI 层就是个 struct { UINT64 Value; }，按值传，用 uint64_t 完全等价
    using PfnGetWindowFromWindowId =
        HRESULT(STDAPICALLTYPE*)(uint64_t, HWND*);

    static PfnGetWindowFromWindowId fn = []() -> PfnGetWindowFromWindowId
    {
        // 先找已加载的，没有再 LoadLibrary
        HMODULE mod = ::GetModuleHandleW(L"Microsoft.Internal.FrameworkUdk.dll");
        if (!mod)
        {
            mod = ::LoadLibraryW(L"Microsoft.Internal.FrameworkUdk.dll");
        }
        if (!mod)
        {
            printf("[popup] FrameworkUdk 加载失败 err=%lu\n", ::GetLastError());
            fflush(stdout);
            return nullptr;
        }
        auto fn = reinterpret_cast<PfnGetWindowFromWindowId>(
            ::GetProcAddress(mod, "Windowing_GetWindowFromWindowId"));
        if (!fn)
        {
            printf("[popup] 找不到 Windowing_GetWindowFromWindowId err=%lu\n",
                   ::GetLastError());
            fflush(stdout);
        }
        return fn;
    }();

    if (!fn)
    {
        return nullptr;
    }
    HWND hwnd = nullptr;
    if (SUCCEEDED(fn(static_cast<uint64_t>(aw.Id().Value), &hwnd)))
    {
        return hwnd;
    }
    return nullptr;
}

}  // namespace app
