// actions.h —— 四个核心动作
//
// 截图 / 开始录屏 / 暂停继续 / 停止，抽成独立函数，给三处共用：
//   · 「截图」「录屏」页的按钮
//   · 全局热键回调（跑在热键线程，不是 UI 线程）
//   · 托盘菜单
//
// 这些函数都不碰 WinUI 的 UI 对象，所以从任意线程调都安全。
// 需要更新界面的地方，调用方自己用 DispatcherQueue 回 UI 线程。
#pragma once

#include <windows.h>
#include <shellapi.h>

#include <string>

#include "capture.h"
#include "countdown.h"
#include "control_bar.h"
#include "toast.h"
#include "config.h"
#include "json_lite.h"
#include "pipe_client.h"
#include "region_picker.h"
#include "preview_window.h"

namespace app
{

namespace detail
{
// 录制控制条要跨函数调用存活，所以放在静态对象里
inline ControlBar& control_bar()
{
    static ControlBar bar;
    return bar;
}
}  // namespace detail


// 动作结果，给调用方决定怎么显示
struct ActionResult
{
    bool ok = false;
    std::wstring message;
    std::wstring file;
};

namespace actions
{

// 一次完整截图：框选 -> 抓屏 -> 存 PNG
inline ActionResult capture_once()
{
    ActionResult r;
    cap::Rect region;
    if (!pick_region(region))
    {
        r.message = L"已取消";
        return r;
    }
    auto& cfg = settings();
    auto path = cap::join(cfg.image_dir, cap::default_filename());

    // 先抓成 HBITMAP，既能存盘也能进剪贴板（不用抓两遍）
    HBITMAP bmp = cap::grab_bitmap(region);
    if (!bmp)
    {
        r.message = L"抓屏失败";
        return r;
    }

    bool copied = false;
    if (cfg.copy_image_to_clipboard)
    {
        copied = cap::copy_to_clipboard(bmp);
    }

    bool saved = cap::save_png(bmp, path);
    ::DeleteObject(bmp);

    if (!saved)
    {
        r.message = L"保存失败";
        show_toast(L"保存失败", L"PNG 编码失败", L"\uE783");
        return r;
    }
    r.ok = true;
    r.file = path;
    r.message = (copied ? L"已复制到剪贴板，并保存：" : L"已保存：") + path;

    // Toast 提示（照 Python 版：复制成功时说一句）
    if (copied)
    {
        show_toast(L"已复制到剪贴板", path, L"\uE8C8");   // Copy
    }

    // 截图后弹预览窗口（照 Python 版 _capture_screenshot 的流程）
    show_preview_window(path);
    if (cfg.open_folder_when_done)
    {
        ::ShellExecuteW(nullptr, L"open", L"explorer.exe",
                        (L"/select,\"" + path + L"\"").c_str(),
                        nullptr, SW_SHOWNORMAL);
    }
    return r;
}

// 开始录屏：框选 -> 管道 start
// 前置声明：定义在本文件后面，控制条回调要提前引用
inline ActionResult toggle_pause();
inline ActionResult stop_recording();

inline ActionResult start_recording()
{
    ActionResult r;
    if (!ipc::service_alive())
    {
        r.message = L"录制服务没在跑（先在「录屏」页点「启动录制服务」）";
        return r;
    }
    cap::Rect region;
    if (!pick_region(region))
    {
        r.message = L"已取消";
        return r;
    }

    auto& cfg = settings();

    // 框选完先倒数（Python 版 CountdownOverlay 的行为），再弹控制条、发 start
    if (cfg.countdown > 0)
    {
        run_countdown(region, cfg.countdown);
    }

    // 录制控制条（照 Python 版 RecordControlBar）
    {
        ControlBar::Callbacks cb;
        cb.on_stop = []
        {
            stop_recording();
            detail::control_bar().destroy();
        };
        cb.on_pause = [](bool paused)
        {
            // toggle_pause() 是切换语义，控制条自己维护暂停状态，
            // 两边初始都是「未暂停」，所以每次切换两边同步。
            auto r = toggle_pause();
            printf("[bar] %s -> %s\n", paused ? "pause" : "resume",
                   r.ok ? "ok" : "FAILED");
            fflush(stdout);
        };
        cb.on_discard = []
        {
            jsonlite::Object req = ipc::make_request("discard");
            auto c = ipc::Client{};
            if (c.connect())
            {
                c.call(req, 2000);
            }
            detail::control_bar().destroy();
            printf("[bar] 已丢弃这段录制\n");
            fflush(stdout);
        };
        cb.on_mic = [](bool on)
        {
            settings().mic_enabled = on;
            settings().save();
            printf("[bar] 麦克风 %s\n", on ? "开" : "关");
            fflush(stdout);
        };
        cb.on_sound = [](bool on)
        {
            settings().system_audio = on;
            settings().save();
            printf("[bar] 系统声音 %s\n", on ? "开" : "关");
            fflush(stdout);
        };
        detail::control_bar().show(
            region, /*preview=*/false,
            settings().mic_enabled, settings().system_audio, cb);
    }

    jsonlite::Object req = ipc::make_request("start");
    req["x"] = jsonlite::Value::make_num(region.x);
    req["y"] = jsonlite::Value::make_num(region.y);
    req["w"] = jsonlite::Value::make_num(region.w);
    req["h"] = jsonlite::Value::make_num(region.h);
    req["fps"] = jsonlite::Value::make_num(cfg.fps);
    req["crf"] = jsonlite::Value::make_num(cfg.crf);
    req["capture_cursor"] = jsonlite::Value::make_bool(cfg.capture_cursor);
    req["out_dir"] = jsonlite::Value::make_str(jsonlite::narrow(cfg.video_dir));

    ipc::Client client;
    auto reply = client.call(req, 3000);
    if (reply.empty())
    {
        r.message = L"发给录制服务失败";
        return r;
    }
    auto okIt = reply.find("ok");
    if (okIt == reply.end() || !okIt->second.as_bool(false))
    {
        auto eIt = reply.find("error");
        auto err = (eIt != reply.end()) ? jsonlite::widen(eIt->second.as_str()) : L"";
        r.message = L"启动失败：" + err;
        return r;
    }
    auto fIt = reply.find("file");
    if (fIt != reply.end())
    {
        r.file = jsonlite::widen(fIt->second.as_str());
    }
    r.ok = true;
    r.message = L"开始录制 " + std::to_wstring(region.w) + L"×"
                + std::to_wstring(region.h);
    return r;
}

// 暂停 / 继续（按当前状态切换）
inline ActionResult toggle_pause()
{
    ActionResult r;
    ipc::Client client;
    auto st = client.call(ipc::make_request("status"));
    auto stateIt = st.find("state");
    auto state = (stateIt != st.end()) ? stateIt->second.as_str("idle") : std::string("idle");
    if (state == "recording")
    {
        client.call(ipc::make_request("pause"));
        r.ok = true;
        r.message = L"已暂停";
    }
    else if (state == "paused")
    {
        client.call(ipc::make_request("resume"));
        r.ok = true;
        r.message = L"已继续";
    }
    else
    {
        r.message = L"当前没有在录制";
    }
    return r;
}

// 停止
inline ActionResult stop_recording()
{
    ActionResult r;
    ipc::Client client;
    auto reply = client.call(ipc::make_request("stop"), 8000);
    if (reply.empty())
    {
        r.message = L"录制服务没有响应";
        return r;
    }
    auto fIt = reply.find("file");
    if (fIt != reply.end())
    {
        r.file = jsonlite::widen(fIt->second.as_str());
    }
    r.ok = true;
    r.message = r.file.empty() ? L"已停止" : L"已保存：" + r.file;
    if (r.ok && !r.file.empty() && settings().open_folder_when_done)
    {
        ::ShellExecuteW(nullptr, L"open", L"explorer.exe",
                        (L"/select,\"" + r.file + L"\"").c_str(),
                        nullptr, SW_SHOWNORMAL);
    }
    return r;
}

}  // namespace actions
}  // namespace app
