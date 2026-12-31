// config.h —— 设置项的读写
//
// 和 Python 版的 winsnip/settings.py 共用同一个文件：
//   %APPDATA%\WinSnipRec\settings.json
//   （WINSNIPREC_HOME 环境变量可以覆盖目录，自测用）
//
// 字段名、默认值、取值域都照 Python 版抄，这样两个实现互相读得懂、
// 用户在任意一边改都能生效。
#pragma once

#include <windows.h>
#include <shlobj.h>

#include <cstdio>
#include <string>

#include "i18n.h"
#include "json_lite.h"

namespace app
{

// 设置项的字段名，写出去时保持这个顺序（好看，也方便 diff）
inline std::vector<std::string> const& setting_keys()
{
    static std::vector<std::string> const keys = {
        "theme",
        "style",
        "language",
        "minimize_animation",
        "animations",
        "minimize_to_tray",
        "open_folder_when_done",
        "backdrop",
        "reveal_strength",
        "backdrop_opacity",
        "update_channel",
        "update_mirror",
        "update_proxy",
        "update_source",
        "update_target",
        "fps",
        "crf",
        "capture_cursor",
        "countdown",
        "system_audio",
        "mic_enabled",
        "mic_device",
        "video_dir",
        "image_dir",
        "hotkey_snip",
        "hotkey_record",
        "hotkey_pause",
        "hotkey_stop",
        "last_mode",
        "last_shape",
        "show_region_hint",
        "copy_image_to_clipboard",
        "show_countdown",
        "onboarded",
    };
    return keys;
}

// ---------------------------------------------------------------------------
// 路径
// ---------------------------------------------------------------------------
// 目录是否真的能创建文件。注意：只看 ACL 不够 ——
// 这台机器上 shell.exe 对 %APPDATA% 有 FullControl 却依然
// CreateFileW err=5，所以必须实际探测写入。
inline bool probe_writable_dir(std::wstring const& path)
{
    ::SHCreateDirectoryExW(nullptr, path.c_str(), nullptr);
    wchar_t probe[MAX_PATH]{};
    swprintf_s(probe, L"%ls\\.winsniprec_write_%lu_%lu.tmp",
               path.c_str(), ::GetCurrentProcessId(), ::GetTickCount());
    HANDLE f = ::CreateFileW(probe, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                             FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (f == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    ::CloseHandle(f);
    ::DeleteFileW(probe);
    return true;
}

inline std::wstring app_data_dir()
{
    // 1) 显式指定的目录（便携版启动.bat / 自测用）—— 尊重调用者，不再探测
    wchar_t buf[MAX_PATH]{};
    DWORD n = ::GetEnvironmentVariableW(L"WINSNIPREC_HOME", buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH)
    {
        std::wstring path = buf;
        ::SHCreateDirectoryExW(nullptr, path.c_str(), nullptr);
        return path;
    }

    // 2) 解析一次并缓存：%APPDATA%\WinSnipRec 优先；
    //    写不了就回退到 exe 目录的 cfg\，再不行到 %LOCALAPPDATA%。
    static std::wstring chosen = []() -> std::wstring
    {
        wchar_t roaming[MAX_PATH]{};
        std::wstring preferred;
        if (SUCCEEDED(::SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, roaming)))
        {
            preferred = std::wstring(roaming) + L"\\WinSnipRec";
        }
        else
        {
            wchar_t profile[MAX_PATH]{};
            ::GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH);
            preferred = std::wstring(profile) + L"\\AppData\\Roaming\\WinSnipRec";
        }

        if (probe_writable_dir(preferred))
        {
            return preferred;
        }

        std::wstring exeDir;
        wchar_t exe[MAX_PATH]{};
        if (::GetModuleFileNameW(nullptr, exe, MAX_PATH) > 0)
        {
            exeDir = exe;
            auto slash = exeDir.find_last_of(L'\\');
            if (slash != std::wstring::npos) { exeDir = exeDir.substr(0, slash); }
        }

        std::wstring local;
        wchar_t localApp[MAX_PATH]{};
        if (SUCCEEDED(::SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localApp)))
        {
            local = std::wstring(localApp) + L"\\WinSnipRec-WinUI\\cfg";
        }

        std::wstring candidates[2];
        if (!exeDir.empty()) { candidates[0] = exeDir + L"\\cfg"; }
        candidates[1] = local;

        for (auto const& cand : candidates)
        {
            if (cand.empty()) { continue; }
            if (probe_writable_dir(cand))
            {
                // 第一次回退时把已有的 settings.json 搬过来，不丢用户配置
                auto oldFile = preferred + L"\\settings.json";
                auto newFile = cand + L"\\settings.json";
                if (::GetFileAttributesW(newFile.c_str()) == INVALID_FILE_ATTRIBUTES
                    && ::GetFileAttributesW(oldFile.c_str()) != INVALID_FILE_ATTRIBUTES)
                {
                    ::CopyFileW(oldFile.c_str(), newFile.c_str(), TRUE);
                }
                return cand;
            }
        }

        // 都不行就仍返回首选目录（保存时会弹失败提示）
        return preferred;
    }();
    return chosen;
}

inline std::wstring settings_path()
{
    return app_data_dir() + L"\\settings.json";
}

inline std::wstring user_subdir(wchar_t const* sub)
{
    wchar_t profile[MAX_PATH]{};
    ::GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH);
    std::wstring p = std::wstring(profile) + L"\\" + sub;
    ::SHCreateDirectoryExW(nullptr, p.c_str(), nullptr);
    return p;
}

inline std::wstring default_videos_dir() { return user_subdir(L"Videos\\录制"); }
inline std::wstring default_pictures_dir() { return user_subdir(L"Pictures\\屏幕截图"); }

// 上一次 save() 的结果：0 = 成功，否则是 Win32 错误码。
// 界面可以查这个值提示用户（比如 %APPDATA% 没权限时）。
inline DWORD& save_error()
{
    static DWORD err = 0;
    return err;
}

// ---------------------------------------------------------------------------
// 设置
// ---------------------------------------------------------------------------
struct Settings
{
    // 外观
    std::wstring theme = L"system";            // system | light | dark
    std::wstring style = L"win11";             // win11 | win10 | system
    std::wstring language = L"system";         // system | zh-Hans | zh-Hant | en | ja
    std::wstring minimize_animation = L"auto"; // auto | native | drawn
    bool animations = true;
    bool minimize_to_tray = false;
    bool open_folder_when_done = false;
    std::wstring backdrop = L"auto";           // auto | native | classic
    // 悬停光效强度（和 Python 版同名字段同语义）
    std::wstring reveal_strength = L"weak";    // weak | normal | strong
    int backdrop_opacity = 72;

    // 更新
    std::wstring update_channel = L"stable";   // stable | preview
    std::wstring update_mirror = L"https://ghfast.top/";
    std::wstring update_proxy;                 // 空 = 跟随系统
    std::wstring update_source = L"github";
    std::wstring update_target = L"https://github.com/mengjunyi616411/WinSnipRec";

    // 录制
    int fps = 30;
    int crf = 20;
    bool capture_cursor = true;
    int countdown = 0;
    bool system_audio = false;

    // 音频
    bool mic_enabled = false;
    std::wstring mic_device;

    // 保存位置
    std::wstring video_dir = default_videos_dir();
    std::wstring image_dir = default_pictures_dir();

    // 快捷键
    std::wstring hotkey_snip = L"Win+Shift+S";
    std::wstring hotkey_record = L"Win+Shift+R";
    std::wstring hotkey_pause = L"Win+Alt+P";
    std::wstring hotkey_stop = L"Win+Alt+Q";

    // 杂项
    // 主界面记着的上次模式和形状（和 Python 版同名同义）
    std::wstring last_mode = L"camera";      // camera | video
    std::wstring last_shape = L"rectangle";  // rectangle | window | fullscreen | freeform

    bool show_region_hint = true;
    bool copy_image_to_clipboard = true;
    bool show_countdown = true;
    bool onboarded = false;

    // 读盘时把本实现不认识的字段原样存下来，写盘时再并回去。
    // 否则 C++ 版一保存就会把 Python 版独有的字段（backdrop_probe_* 之类）抹掉。
    jsonlite::Object unknown;

    static Settings load()
    {
        Settings s;
        auto path = settings_path();
        HANDLE f = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE)
        {
            return s;
        }
        LARGE_INTEGER size{};
        ::GetFileSizeEx(f, &size);
        std::string raw(static_cast<size_t>(size.QuadPart), '\0');
        DWORD read = 0;
        if (!raw.empty())
        {
            ::ReadFile(f, raw.data(), static_cast<DWORD>(raw.size()), &read, nullptr);
            raw.resize(read);
        }
        ::CloseHandle(f);
        // 去掉可能的 UTF-8 BOM
        if (raw.size() >= 3 && static_cast<unsigned char>(raw[0]) == 0xEF
            && static_cast<unsigned char>(raw[1]) == 0xBB
            && static_cast<unsigned char>(raw[2]) == 0xBF)
        {
            raw.erase(0, 3);
        }
        auto parsed = jsonlite::parse(raw);
        s.apply(parsed);
        // 记下本实现不处理的键
        for (auto const& kv : parsed)
        {
            bool known = false;
            for (auto const& k : setting_keys())
            {
                if (k == kv.first) { known = true; break; }
            }
            if (!known)
            {
                s.unknown[kv.first] = kv.second;
            }
        }
        return s;
    }

    void save() const
    {
        jsonlite::Object o;
        o["theme"] = jsonlite::Value::make_str(jsonlite::narrow(theme));
        o["style"] = jsonlite::Value::make_str(jsonlite::narrow(style));
        o["language"] = jsonlite::Value::make_str(jsonlite::narrow(language));
        o["minimize_animation"] = jsonlite::Value::make_str(jsonlite::narrow(minimize_animation));
        o["animations"] = jsonlite::Value::make_bool(animations);
        o["minimize_to_tray"] = jsonlite::Value::make_bool(minimize_to_tray);
        o["open_folder_when_done"] = jsonlite::Value::make_bool(open_folder_when_done);
        o["backdrop"] = jsonlite::Value::make_str(jsonlite::narrow(backdrop));
        o["reveal_strength"] = jsonlite::Value::make_str(jsonlite::narrow(reveal_strength));
        o["backdrop_opacity"] = jsonlite::Value::make_num(backdrop_opacity);

        o["update_channel"] = jsonlite::Value::make_str(jsonlite::narrow(update_channel));
        o["update_mirror"] = jsonlite::Value::make_str(jsonlite::narrow(update_mirror));
        o["update_proxy"] = jsonlite::Value::make_str(jsonlite::narrow(update_proxy));
        o["update_source"] = jsonlite::Value::make_str(jsonlite::narrow(update_source));
        o["update_target"] = jsonlite::Value::make_str(jsonlite::narrow(update_target));

        o["fps"] = jsonlite::Value::make_num(fps);
        o["crf"] = jsonlite::Value::make_num(crf);
        o["capture_cursor"] = jsonlite::Value::make_bool(capture_cursor);
        o["countdown"] = jsonlite::Value::make_num(countdown);
        o["system_audio"] = jsonlite::Value::make_bool(system_audio);

        o["mic_enabled"] = jsonlite::Value::make_bool(mic_enabled);
        o["mic_device"] = jsonlite::Value::make_str(jsonlite::narrow(mic_device));

        o["video_dir"] = jsonlite::Value::make_str(jsonlite::narrow(video_dir));
        o["image_dir"] = jsonlite::Value::make_str(jsonlite::narrow(image_dir));

        o["hotkey_snip"] = jsonlite::Value::make_str(jsonlite::narrow(hotkey_snip));
        o["hotkey_record"] = jsonlite::Value::make_str(jsonlite::narrow(hotkey_record));
        o["hotkey_pause"] = jsonlite::Value::make_str(jsonlite::narrow(hotkey_pause));
        o["hotkey_stop"] = jsonlite::Value::make_str(jsonlite::narrow(hotkey_stop));

        o["last_mode"] = jsonlite::Value::make_str(jsonlite::narrow(last_mode));
        o["last_shape"] = jsonlite::Value::make_str(jsonlite::narrow(last_shape));
        o["show_region_hint"] = jsonlite::Value::make_bool(show_region_hint);
        o["copy_image_to_clipboard"] = jsonlite::Value::make_bool(copy_image_to_clipboard);
        o["show_countdown"] = jsonlite::Value::make_bool(show_countdown);
        o["onboarded"] = jsonlite::Value::make_bool(onboarded);

        // 把不认识的字段并回去，保持和 Python 版的双向兼容
        for (auto const& kv : unknown)
        {
            if (o.find(kv.first) == o.end())
            {
                o[kv.first] = kv.second;
            }
        }

        auto text = jsonlite::dump(o, setting_keys());
        auto path = settings_path();
        HANDLE f = ::CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                                 CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE)
        {
            DWORD err = ::GetLastError();
            printf("[config] CreateFileW failed err=%lu for ", err);
            wprintf(L"%ls\n", path.c_str());
            // 诊断：逐项排查是权限、占用还是属性问题
            {
                DWORD attr = ::GetFileAttributesW(path.c_str());
                if (attr == INVALID_FILE_ATTRIBUTES)
                {
                    printf("[config]   attrs: 文件不存在\n");
                }
                else
                {
                    printf("[config]   attrs: 0x%08lX 只读=%d 隐藏=%d 系统=%d 目录=%d\n",
                           attr,
                           (attr & FILE_ATTRIBUTE_READONLY) ? 1 : 0,
                           (attr & FILE_ATTRIBUTE_HIDDEN) ? 1 : 0,
                           (attr & FILE_ATTRIBUTE_SYSTEM) ? 1 : 0,
                           (attr & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0);
                }
                HANDLE h1 = ::CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                          nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
                printf("[config]   OPEN_EXISTING + share_read: %s\n",
                       h1 == INVALID_HANDLE_VALUE ? "FAILED" : "ok");
                if (h1 != INVALID_HANDLE_VALUE) { ::CloseHandle(h1); }
                auto probe = path + L".probe";
                HANDLE h3 = ::CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr,
                                          CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                printf("[config]   同目录建临时文件: %s\n",
                       h3 == INVALID_HANDLE_VALUE ? "FAILED" : "ok");
                if (h3 != INVALID_HANDLE_VALUE)
                {
                    ::CloseHandle(h3);
                    ::DeleteFileW(probe.c_str());
                }
                fflush(stdout);
            }
            save_error() = err;
            return;
        }
        save_error() = 0;
        DWORD written = 0;
        BOOL ok = ::WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
        DWORD werr = ok ? 0 : ::GetLastError();
        ::CloseHandle(f);
        save_error() = werr;
        printf("[config] save: bytes=%lu/%zu ok=%d err=%lu\n",
               written, text.size(), ok ? 1 : 0, werr);
        fflush(stdout);
    }

private:
    void apply(jsonlite::Object const& o)
    {
        auto str = [&](char const* k, std::wstring& dst)
        {
            auto it = o.find(k);
            if (it != o.end() && it->second.type == jsonlite::Value::Type::String)
            {
                dst = jsonlite::widen(it->second.str);
            }
        };
        auto boolean = [&](char const* k, bool& dst)
        {
            auto it = o.find(k);
            if (it != o.end() && it->second.type == jsonlite::Value::Type::Bool)
            {
                dst = it->second.b;
            }
        };
        auto integer = [&](char const* k, int& dst)
        {
            auto it = o.find(k);
            if (it != o.end() && it->second.type == jsonlite::Value::Type::Number)
            {
                dst = it->second.as_int(dst);
            }
        };

        str("theme", theme);
        str("style", style);
        str("language", language);
        str("minimize_animation", minimize_animation);
        boolean("animations", animations);
        boolean("minimize_to_tray", minimize_to_tray);
        boolean("open_folder_when_done", open_folder_when_done);
        str("backdrop", backdrop);
        str("reveal_strength", reveal_strength);
        integer("backdrop_opacity", backdrop_opacity);

        str("update_channel", update_channel);
        str("update_mirror", update_mirror);
        str("update_proxy", update_proxy);
        str("update_source", update_source);
        str("update_target", update_target);

        integer("fps", fps);
        integer("crf", crf);
        boolean("capture_cursor", capture_cursor);
        integer("countdown", countdown);
        boolean("system_audio", system_audio);

        boolean("mic_enabled", mic_enabled);
        str("mic_device", mic_device);

        str("video_dir", video_dir);
        str("image_dir", image_dir);

        str("hotkey_snip", hotkey_snip);
        str("hotkey_record", hotkey_record);
        str("hotkey_pause", hotkey_pause);
        str("hotkey_stop", hotkey_stop);

        str("last_mode", last_mode);
        str("last_shape", last_shape);
        boolean("show_region_hint", show_region_hint);
        boolean("copy_image_to_clipboard", copy_image_to_clipboard);
        boolean("show_countdown", show_countdown);
        boolean("onboarded", onboarded);

        sanitise();
    }

    void sanitise()
    {
        if (fps < 5) { fps = 5; }
        if (fps > 60) { fps = 60; }
        if (crf < 0) { crf = 0; }
        if (crf > 51) { crf = 51; }
        if (theme != L"system" && theme != L"light" && theme != L"dark") { theme = L"system"; }
        if (style != L"win11" && style != L"win10" && style != L"system") { style = L"win11"; }
        if (minimize_animation != L"auto" && minimize_animation != L"native"
            && minimize_animation != L"drawn")
        {
            minimize_animation = L"auto";
        }
        if (countdown != 0 && countdown != 3 && countdown != 5 && countdown != 10) { countdown = 0; }
        if (reveal_strength != L"weak" && reveal_strength != L"normal"
            && reveal_strength != L"strong")
        {
            reveal_strength = L"weak";
        }
        if (last_mode != L"camera" && last_mode != L"video") { last_mode = L"camera"; }
        if (last_shape != L"rectangle" && last_shape != L"window"
            && last_shape != L"fullscreen" && last_shape != L"freeform")
        {
            last_shape = L"rectangle";
        }
        if (video_dir.empty()) { video_dir = default_videos_dir(); }
        if (image_dir.empty()) { image_dir = default_pictures_dir(); }
        ::SHCreateDirectoryExW(nullptr, video_dir.c_str(), nullptr);
        ::SHCreateDirectoryExW(nullptr, image_dir.c_str(), nullptr);
    }
};

// 全进程共用一份
inline Settings& settings()
{
    static Settings instance = Settings::load();
    return instance;
}

}  // namespace app
