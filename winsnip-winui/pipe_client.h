// pipe_client.h —— 命名管道客户端（和 tools/recorder_service.py 对话）
//
// 协议：每条消息 = 4 字节小端长度 + UTF-8 JSON 正文，一问一答。
// JSON 用 json_lite.h 处理 —— 请求和回复都是扁平对象，够用。
//
// 管道名：\\.\pipe\WinSnipRecRecorder
#pragma once

#include <windows.h>

#include <cstdint>
#include <string>

#include "json_lite.h"

namespace ipc
{

constexpr wchar_t const* kRecorderPipe = L"\\\\.\\pipe\\WinSnipRecRecorder";

// 一次连接 = 一次请求。服务端每个连接可以处理多条命令，
// 但这里为了简单起见，每次调用都新建连接（开销很小，管道是内存的）。
class Client
{
public:
    Client() = default;
    Client(Client const&) = delete;
    Client& operator=(Client const&) = delete;
    ~Client() { close(); }

    // 连接。timeout_ms 是 Waiting 的时长。
    bool connect(wchar_t const* name = kRecorderPipe, DWORD timeout_ms = 800)
    {
        close();
        if (!::WaitNamedPipeW(name, timeout_ms))
        {
            // 管道不存在（服务没起）或超时
            last_error_ = ::GetLastError();
            return false;
        }
        handle_ = ::CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                OPEN_EXISTING, 0, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE)
        {
            last_error_ = ::GetLastError();
            return false;
        }
        // 字节模式，和服务端 PIPE_TYPE_BYTE 对齐
        DWORD mode = PIPE_READMODE_BYTE;
        ::SetNamedPipeHandleState(handle_, &mode, nullptr, nullptr);
        return true;
    }

    bool connected() const { return handle_ != INVALID_HANDLE_VALUE; }

    void close()
    {
        if (handle_ != INVALID_HANDLE_VALUE)
        {
            ::CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
        }
    }

    DWORD last_error() const { return last_error_; }

    // 发一条命令并读回复。失败时返回空对象，错误在 last_error_。
    jsonlite::Object call(jsonlite::Object const& request, DWORD timeout_ms = 800)
    {
        jsonlite::Object empty;
        if (!connect(kRecorderPipe, timeout_ms))
        {
            return empty;
        }
        auto body = jsonlite::dump(request);
        if (!write_all(body))
        {
            return empty;
        }
        std::string reply;
        if (!read_all(reply))
        {
            return empty;
        }
        return jsonlite::parse(reply);
    }

private:
    bool write_all(std::string const& body)
    {
        uint32_t size = static_cast<uint32_t>(body.size());
        std::string framed;
        framed.reserve(4 + body.size());
        framed.push_back(static_cast<char>(size & 0xFF));
        framed.push_back(static_cast<char>((size >> 8) & 0xFF));
        framed.push_back(static_cast<char>((size >> 16) & 0xFF));
        framed.push_back(static_cast<char>((size >> 24) & 0xFF));
        framed += body;

        size_t off = 0;
        while (off < framed.size())
        {
            DWORD written = 0;
            DWORD chunk = static_cast<DWORD>(framed.size() - off);
            if (!::WriteFile(handle_, framed.data() + off, chunk, &written, nullptr)
                || written == 0)
            {
                last_error_ = ::GetLastError();
                return false;
            }
            off += written;
        }
        return true;
    }

    bool read_exact(char* dst, DWORD n)
    {
        DWORD got = 0;
        while (got < n)
        {
            DWORD read = 0;
            if (!::ReadFile(handle_, dst + got, n - got, &read, nullptr) || read == 0)
            {
                last_error_ = ::GetLastError();
                return false;
            }
            got += read;
        }
        return true;
    }

    bool read_all(std::string& out)
    {
        char header[4]{};
        if (!read_exact(header, 4))
        {
            return false;
        }
        uint32_t size = static_cast<uint32_t>(static_cast<unsigned char>(header[0]))
                        | (static_cast<uint32_t>(static_cast<unsigned char>(header[1])) << 8)
                        | (static_cast<uint32_t>(static_cast<unsigned char>(header[2])) << 16)
                        | (static_cast<uint32_t>(static_cast<unsigned char>(header[3])) << 24);
        if (size == 0 || size > 16u * 1024u * 1024u)
        {
            last_error_ = ERROR_INVALID_DATA;
            return false;
        }
        out.assign(size, '\0');
        return read_exact(out.data(), size);
    }

    HANDLE handle_ = INVALID_HANDLE_VALUE;
    DWORD last_error_ = 0;
};

// ---- 便捷封装 ----

inline jsonlite::Object make_request(std::string const& cmd)
{
    jsonlite::Object o;
    o["cmd"] = jsonlite::Value::make_str(cmd);
    return o;
}

// 服务在不在
inline bool service_alive()
{
    Client c;
    auto r = c.call(make_request("ping"), 300);
    auto it = r.find("pong");
    return it != r.end() && it->second.as_bool(false);
}

}  // namespace ipc
