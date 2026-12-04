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

// 生成默认文件名：2026-12-04_193045_截图.png
inline std::wstring default_filename(std::wstring const& prefix = L"截图")
{
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    wchar_t buf[128]{};
    swprintf_s(buf, L"%04d-%02d-%02d_%02d%02d%02d_%ls.png",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
               prefix.c_str());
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
