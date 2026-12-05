// update.h —— 更新检查
//
// 照 Python 版 winsnip/update.py（306 行）。只回答两件事：
//   1. 有没有比当前版本更新的 release
//   2. 有的话把用户送到哪个网址
//
// 不下载、不安装 —— 和 Python 版一样只做只读检查。
//
// ## 数据源
//
// github：https://api.github.com/repos/<owner>/<repo>/releases/latest
//   （或 prerelease 通道用 /releases 取第一个 prerelease）
//
// ## 为什么用正则而不是 JSON 解析
//
// 项目里的 json_lite.h 只支持**扁平**对象，而 GitHub 的 release JSON 是嵌套的
// （assets 数组、author 对象…）。给它扩展成通用解析器不划算，
// 这里只取 tag_name / html_url / body 三个字段，用正则提取足够了。
//
// ## WinHTTP
//
// 系统自带，链接 winhttp.lib。走 WINHTTP_ACCESS_TYPE_DEFAULT_PROXY 就能
// 自动跟随 Windows 系统代理，对应 Python 版的 system_proxy()。
#pragma once

#include <windows.h>
#include <winhttp.h>

#include <cstdio>
#include <string>
#include <vector>

#include "config.h"

namespace app
{

namespace update
{

//: 官方仓库；设置里没配置更新源时查这里
inline constexpr wchar_t const* kDefaultRepo = L"mengjunyi616411/WinSnipRec";

//: 当前版本（和 Python 版 winsnip/__init__.py 对齐）
inline constexpr wchar_t const* kCurrentVersion = L"1.5.0-beta.2";

struct UpdateInfo
{
    bool found = false;          // 是否找到更新的版本
    std::wstring version;        // "v1.5.1"
    std::wstring notes;          // release body（截断到 2000 字符）
    std::wstring url;            // html_url
    std::wstring error;          // 检查失败的原因
};

// ---- 版本比较 ----
//
// 'v1.4.2' -> (1,4,2)。
// 只比较数字段，预发布后缀（-beta.2）忽略 —— 和 Python 版 _version_tuple 一致。
inline std::vector<int> version_tuple(std::wstring const& text)
{
    std::wstring cleaned = text;
    while (!cleaned.empty() && (cleaned.front() == L' ' || cleaned.front() == L'\t'))
    {
        cleaned.erase(cleaned.begin());
    }
    if (!cleaned.empty() && (cleaned.front() == L'v' || cleaned.front() == L'V'))
    {
        cleaned.erase(cleaned.begin());
    }
    // 去掉 - 和 + 之后的部分
    auto cut = cleaned.find_first_of(L"-+");
    if (cut != std::wstring::npos)
    {
        cleaned = cleaned.substr(0, cut);
    }

    std::vector<int> out;
    int cur = 0;
    bool inNumber = false;
    for (wchar_t ch : cleaned)
    {
        if (ch >= L'0' && ch <= L'9')
        {
            cur = cur * 10 + (ch - L'0');
            inNumber = true;
        }
        else if (inNumber)
        {
            out.push_back(cur);
            cur = 0;
            inNumber = false;
        }
    }
    if (inNumber)
    {
        out.push_back(cur);
    }
    if (out.empty())
    {
        out.push_back(0);
    }
    return out;
}

inline bool is_newer(std::wstring const& candidate,
                     std::wstring const& current = kCurrentVersion)
{
    auto a = version_tuple(candidate);
    auto b = version_tuple(current);
    size_t n = a.size() > b.size() ? a.size() : b.size();
    for (size_t i = 0; i < n; ++i)
    {
        int x = i < a.size() ? a[i] : 0;
        int y = i < b.size() ? b[i] : 0;
        if (x != y)
        {
            return x > y;
        }
    }
    return false;
}

// ---- HTTP ----

namespace detail
{

// 把 UTF-8 字符串转宽字符（GitHub 返回 UTF-8）
inline std::wstring widen_utf8(std::string const& s)
{
    if (s.empty())
    {
        return {};
    }
    int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(),
                                  static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0)
    {
        return {};
    }
    std::wstring out(static_cast<size_t>(n), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                          out.data(), n);
    return out;
}

// 简单 GET，返回响应体（UTF-8 字节）。失败时 error 里带原因。
inline bool http_get(std::wstring const& host,
                     std::wstring const& path,
                     std::string& body,
                     std::wstring& error,
                     std::wstring const& extra_headers = {})
{
    HINTERNET session = ::WinHttpOpen(
        (std::wstring(L"WinSnipRec/") + kCurrentVersion
         + L" (+https://github.com)").c_str(),
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session)
    {
        error = L"WinHttpOpen 失败";
        return false;
    }

    // 8 秒超时（照 Python 版 TIMEOUT = 8.0）
    ::WinHttpSetTimeouts(session, 8000, 8000, 8000, 8000);

    HINTERNET connect = ::WinHttpConnect(session, host.c_str(),
                                         INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!connect)
    {
        error = L"连接失败";
        ::WinHttpCloseHandle(session);
        return false;
    }

    HINTERNET request = ::WinHttpOpenRequest(
        connect, L"GET", path.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
        WINHTTP_FLAG_SECURE);
    if (!request)
    {
        error = L"创建请求失败";
        ::WinHttpCloseHandle(connect);
        ::WinHttpCloseHandle(session);
        return false;
    }

    std::wstring headers = L"Accept: application/vnd.github+json\r\n"
                           L"User-Agent: WinSnipRec/" +
                           std::wstring(kCurrentVersion) + L"\r\n";
    if (!extra_headers.empty())
    {
        headers += extra_headers;
    }

    BOOL sent = ::WinHttpSendRequest(
        request, headers.c_str(), static_cast<DWORD>(-1),
        WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (!sent || !::WinHttpReceiveResponse(request, nullptr))
    {
        error = L"请求失败（网络不通或被拦）";
        ::WinHttpCloseHandle(request);
        ::WinHttpCloseHandle(connect);
        ::WinHttpCloseHandle(session);
        return false;
    }

    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    ::WinHttpQueryHeaders(request,
                          WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                          WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
                          WINHTTP_NO_HEADER_INDEX);
    if (status != 200)
    {
        wchar_t buf[64]{};
        swprintf_s(buf, L"HTTP %lu", status);
        error = buf;
        ::WinHttpCloseHandle(request);
        ::WinHttpCloseHandle(connect);
        ::WinHttpCloseHandle(session);
        return false;
    }

    // 读响应体
    body.clear();
    DWORD available = 0;
    do
    {
        if (!::WinHttpQueryDataAvailable(request, &available))
        {
            break;
        }
        if (available == 0)
        {
            break;
        }
        std::string chunk(available, '\0');
        DWORD read = 0;
        if (!::WinHttpReadData(request, chunk.data(), available, &read))
        {
            break;
        }
        chunk.resize(read);
        body += chunk;
        if (body.size() > 4u * 1024u * 1024u)
        {
            break;   // 4MB 上限，防止意外拉大文件
        }
    } while (available > 0);

    ::WinHttpCloseHandle(request);
    ::WinHttpCloseHandle(connect);
    ::WinHttpCloseHandle(session);
    return true;
}

// 从 JSON 里抠一个字符串字段（值里可能有转义，只处理常见几种）
inline std::wstring json_field(std::string const& json, std::string const& key)
{
    std::string needle = "\"" + key + "\"";
    auto pos = json.find(needle);
    if (pos == std::string::npos)
    {
        return {};
    }
    auto colon = json.find(':', pos + needle.size());
    if (colon == std::string::npos)
    {
        return {};
    }
    auto quote = json.find('"', colon);
    if (quote == std::string::npos)
    {
        return {};
    }
    std::string out;
    for (size_t i = quote + 1; i < json.size(); ++i)
    {
        char ch = json[i];
        if (ch == '\\' && i + 1 < json.size())
        {
            char next = json[++i];
            switch (next)
            {
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u':
                // \uXXXX 只处理 BMP，代理对跳过
                if (i + 4 < json.size())
                {
                    std::string hex = json.substr(i + 1, 4);
                    i += 4;
                    unsigned int cp = static_cast<unsigned int>(std::stoul(hex, nullptr, 16));
                    // UTF-8 编码
                    if (cp < 0x80)
                    {
                        out += static_cast<char>(cp);
                    }
                    else if (cp < 0x800)
                    {
                        out += static_cast<char>(0xC0 | (cp >> 6));
                        out += static_cast<char>(0x80 | (cp & 0x3F));
                    }
                    else
                    {
                        out += static_cast<char>(0xE0 | (cp >> 12));
                        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                        out += static_cast<char>(0x80 | (cp & 0x3F));
                    }
                }
                break;
            default: out += next; break;
            }
        }
        else if (ch == '"')
        {
            break;
        }
        else
        {
            out += ch;
        }
    }
    return widen_utf8(out);
}

}  // namespace detail

// 检查更新。repo 为空时用 kDefaultRepo。
// channel：stable（默认，取 latest）/ prerelease（取第一个 prerelease）
inline UpdateInfo check(std::wstring const& repo = L"",
                        std::wstring const& channel = L"stable")
{
    UpdateInfo info;

    std::wstring owner_repo = repo.empty() ? std::wstring(kDefaultRepo) : repo;
    std::wstring host = L"api.github.com";
    std::wstring path;

    if (channel == L"prerelease")
    {
        // /releases 返回数组，取第一个有 tag_name 的
        path = L"/repos/" + owner_repo + L"/releases?per_page=5";
    }
    else
    {
        path = L"/repos/" + owner_repo + L"/releases/latest";
    }

    std::string body;
    std::wstring error;
    if (!detail::http_get(host, path, body, error, L"Accept: application/vnd.github+json\r\n"))
    {
        info.error = error;
        return info;
    }

    // prerelease 通道返回数组：把第一段对象的 tag_name/html_url 抠出来即可，
    // 因为数组里每个对象都紧跟着自己的字段，找第一个出现的就够。
    std::wstring tag = detail::json_field(body, "tag_name");
    if (tag.empty())
    {
        info.error = L"响应里没有 tag_name（可能仓库没有 release）";
        return info;
    }

    std::wstring notes = detail::json_field(body, "body");
    std::wstring url = detail::json_field(body, "html_url");
    if (url.empty())
    {
        url = L"https://github.com/" + owner_repo + L"/releases";
    }

    info.version = tag;
    // body 截断到 2000 字符，避免界面被超长 notes 撑爆
    if (notes.size() > 2000)
    {
        notes = notes.substr(0, 2000) + L"…";
    }
    info.notes = notes;
    info.url = url;
    info.found = is_newer(tag);
    return info;
}

// GitHub 下载加速前缀（照 Python 版 mirror_url）
inline std::wstring mirror_url(std::wstring const& url, std::wstring const& prefix)
{
    if (prefix.empty() || url.empty())
    {
        return url;
    }
    if (prefix.find(L"://") != std::wstring::npos)
    {
        // https://ghfast.top/ 这种形式：直接拼
        std::wstring p = prefix;
        if (!p.empty() && p.back() != L'/')
        {
            p += L'/';
        }
        return p + url;
    }
    return url;
}

}  // namespace update
}  // namespace app
