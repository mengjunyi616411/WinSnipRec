// capture.h —— 屏幕捕获与 PNG 保存
//
// 抓屏用 GDI 的 BitBlt（最稳、不依赖 Windows.Graphics.Capture 的
// 权限与图形栈要求），存盘用 WIC（Windows Imaging Component）。
//
// 为什么不用 Windows.Graphics.Capture：
//   那套要给窗口画 DWM 缩略图、要处理帧池与 D3D 设备，unpackaged 纯 C++
//   里配置很重；而 BitBlt 对"整屏 / 矩形区域"这种需求已经够用。
//   代价：抓不到受保护内容（DRM 视频会黑）、在部分独占全屏游戏上失效。
#pragma once

#include <windows.h>
#include <gdiplus.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <string>
#include <vector>

namespace cap
{

using Microsoft::WRL::ComPtr;

// 物理像素下的矩形（抓屏一律用物理像素，避免 DPI 缩放错位）
struct Rect
{
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    bool empty() const { return w <= 0 || h <= 0; }
};

// 所有显示器的并集（物理像素）
inline Rect virtual_screen_rect()
{
    Rect r;
    r.x = ::GetSystemMetrics(SM_XVIRTUALSCREEN);
    r.y = ::GetSystemMetrics(SM_YVIRTUALSCREEN);
    r.w = ::GetSystemMetrics(SM_CXVIRTUALSCREEN);
    r.h = ::GetSystemMetrics(SM_CYVIRTUALSCREEN);
    return r;
}

// 用 BitBlt 抓一块屏幕到 32 位 DIB
//
// screen 用物理像素（virtual_screen_rect 的坐标系）。
// 返回的 HBITMAP 由调用方 DeleteObject。
inline HBITMAP grab_bitmap(Rect const& screen, HDC* out_dc = nullptr)
{
    HDC screenDC = ::GetDC(nullptr);
    if (!screenDC)
    {
        return nullptr;
    }
    HDC memDC = ::CreateCompatibleDC(screenDC);
    HBITMAP bmp = ::CreateCompatibleBitmap(screenDC, screen.w, screen.h);
    if (!memDC || !bmp)
    {
        if (memDC) { ::DeleteDC(memDC); }
        if (bmp) { ::DeleteObject(bmp); }
        ::ReleaseDC(nullptr, screenDC);
        return nullptr;
    }
    HGDIOBJ old = ::SelectObject(memDC, bmp);
    BOOL ok = ::BitBlt(memDC, 0, 0, screen.w, screen.h,
                       screenDC, screen.x, screen.y, SRCCOPY | CAPTUREBLT);
    ::SelectObject(memDC, old);
    ::ReleaseDC(nullptr, screenDC);

    if (!ok)
    {
        ::DeleteObject(bmp);
        ::DeleteDC(memDC);
        return nullptr;
    }
    if (out_dc)
    {
        *out_dc = memDC;      // 调用方负责 DeleteDC
    }
    else
    {
        ::DeleteDC(memDC);
    }
    return bmp;
}

// 把 HBITMAP 写成 PNG。返回 false 表示失败。
inline bool save_png(HBITMAP bmp, std::wstring const& path)
{
    if (!bmp || path.empty())
    {
        return false;
    }

    ComPtr<IWICImagingFactory> factory;
    if (FAILED(::CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                                  CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&factory))))
    {
        return false;
    }

    ComPtr<IWICBitmapEncoder> encoder;
    if (FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)))
    {
        return false;
    }

    ComPtr<IWICStream> stream;
    if (FAILED(factory->CreateStream(&stream)))
    {
        return false;
    }
    if (FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)))
    {
        return false;
    }
    if (FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)))
    {
        return false;
    }

    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> props;
    if (FAILED(encoder->CreateNewFrame(&frame, &props)))
    {
        return false;
    }
    if (FAILED(frame->Initialize(props.Get())))
    {
        return false;
    }

    // 从 HBITMAP 建 WIC 位图
    ComPtr<IWICBitmap> wicBmp;
    if (FAILED(factory->CreateBitmapFromHBITMAP(bmp, nullptr,
                                                WICBitmapIgnoreAlpha, &wicBmp)))
    {
        return false;
    }

    UINT w = 0;
    UINT h = 0;
    wicBmp->GetSize(&w, &h);
    if (FAILED(frame->SetSize(w, h)))
    {
        return false;
    }
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(frame->SetPixelFormat(&format)))
    {
        return false;
    }
    if (FAILED(frame->WriteSource(wicBmp.Get(), nullptr)))
    {
        return false;
    }
    if (FAILED(frame->Commit()))
    {
        return false;
    }
    if (FAILED(encoder->Commit()))
    {
        return false;
    }
    return true;
}

// 抓一块屏幕直接存成 PNG。返回是否成功。
inline bool grab_to_png(Rect const& screen, std::wstring const& path,
                        char const** why = nullptr)
{
    auto fail = [&](char const* reason)
    {
        if (why) { *why = reason; }
        return false;
    };
    if (screen.empty())
    {
        return fail("empty region");
    }
    HBITMAP bmp = grab_bitmap(screen);
    if (!bmp)
    {
        return fail("BitBlt failed");
    }
    bool ok = save_png(bmp, path);
    ::DeleteObject(bmp);
    if (!ok)
    {
        return fail("WIC save failed");
    }
    return true;
}

// 把 PNG 文件解码成 HBITMAP。
//
// 用 GDI+ 而不是 WIC —— wincodec.h 里没有 CreateHBITMAPFromSource
// （那是 IWICImagingFactory2 的文档 API，但这个 SDK 的头里没声明），
// 而 IWICBitmap 也没有 GetHBITMAP。手工从 IWICBitmapSource 读像素再
// CreateDIBitmap 太长，GDI+ 的 Bitmap::FromFile + GetHBITMAP 一行搞定。
//
// GDI+ 需要一次性初始化，这里用函数内静态变量保证只做一次。
inline HBITMAP load_png_as_bitmap(std::wstring const& path)
{
    static bool gdi_ready = false;
    if (!gdi_ready)
    {
        Gdiplus::GdiplusStartupInput input;
        ULONG_PTR token = 0;
        if (Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok)
        {
            gdi_ready = true;
        }
        else
        {
            return nullptr;
        }
    }

    Gdiplus::Bitmap bmp(path.c_str(), FALSE);
    if (bmp.GetLastStatus() != Gdiplus::Ok)
    {
        return nullptr;
    }
    HBITMAP out = nullptr;
    if (bmp.GetHBITMAP(Gdiplus::Color(255, 0, 0, 0), &out) != Gdiplus::Ok)
    {
        return nullptr;
    }
    return out;
}

// 把 HBITMAP 复制到剪贴板（CF_DIB）。
//
// DIB 不支持 alpha 通道，所以统一转成 24 位 BGR。截图没有透明区域，
// 这不会丢信息，反而比带 alpha 更兼容（很多老程序不认 32 位 DIB）。
inline bool copy_to_clipboard(HBITMAP bmp)
{
    if (!bmp)
    {
        return false;
    }

    BITMAP bm{};
    if (!::GetObjectW(bmp, sizeof(bm), &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0)
    {
        return false;
    }
    int w = bm.bmWidth;
    int h = bm.bmHeight;
    // DIB 每行 4 字节对齐，24 位 = 3 字节/像素
    int stride = ((w * 3 + 3) / 4) * 4;
    DWORD pixelBytes = static_cast<DWORD>(stride * h);

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = h;          // 正数 = 自底向上，和 GetDIBits 默认一致
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 24;
    bi.bmiHeader.biCompression = BI_RGB;
    bi.bmiHeader.biSizeImage = pixelBytes;

    HDC screenDC = ::GetDC(nullptr);
    if (!screenDC)
    {
        return false;
    }

    // DIB 总大小 = 头 + 调色板（24 位没有调色板）+ 像素
    SIZE_T total = sizeof(BITMAPINFOHEADER) + pixelBytes;
    HGLOBAL mem = ::GlobalAlloc(GMEM_MOVEABLE, total);
    if (!mem)
    {
        ::ReleaseDC(nullptr, screenDC);
        return false;
    }
    auto* dst = static_cast<BYTE*>(::GlobalLock(mem));
    if (!dst)
    {
        ::GlobalFree(mem);
        ::ReleaseDC(nullptr, screenDC);
        return false;
    }
    memcpy(dst, &bi.bmiHeader, sizeof(BITMAPINFOHEADER));
    int lines = ::GetDIBits(screenDC, bmp, 0, static_cast<UINT>(h),
                            dst + sizeof(BITMAPINFOHEADER), &bi, DIB_RGB_COLORS);
    ::GlobalUnlock(mem);
    ::ReleaseDC(nullptr, screenDC);
    if (lines == 0)
    {
        ::GlobalFree(mem);
        return false;
    }

    // 写剪贴板
    if (!::OpenClipboard(nullptr))
    {
        ::GlobalFree(mem);
        return false;
    }
    ::EmptyClipboard();
    // SetClipboardData 成功后所有权归系统，不能自己 Free
    if (!::SetClipboardData(CF_DIB, mem))
    {
        ::GlobalFree(mem);
        ::CloseClipboard();
        return false;
    }
    ::CloseClipboard();
    return true;
}

// 生成默认文件名。
// 格式照 Python 版 main_window.py 的 f"截图 {stamp}.png"，
// stamp = strftime("%Y-%m-%d %H%M%S") -> "截图 2026-12-05 160000.png"
inline std::wstring default_filename(std::wstring const& prefix = L"截图")
{
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    wchar_t buf[192]{};
    swprintf_s(buf, L"%ls %04d-%02d-%02d %02d%02d%02d.png",
               prefix.c_str(),
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

// 把文件路径拼到目录后面（目录末尾的斜杠重复也能处理）
inline std::wstring join(std::wstring dir, std::wstring const& name)
{
    while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/'))
    {
        dir.pop_back();
    }
    return dir + L"\\" + name;
}

}  // namespace cap
