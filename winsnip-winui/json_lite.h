// json_lite.h —— 够用的极简 JSON
//
// settings.json 是扁平的 key-value 对象（字符串 / 数字 / 布尔 / null），
// 不需要数组嵌套、不需要完整 RFC 支持。为这个场景手写一份，
// 避免引入第三方库（本机没有 vcpkg / CMake）。
//
// 支持：
//   顶层对象 { "k": v, ... }
//   v 可以是 "字符串"（含 \" \\ \/ \n \t \uXXXX）/ 数字 / true / false / null
// 不支持：数组、嵌套对象（遇到就跳过该项，不报错）
//
// 和 Python 版的字段名保持一致，两边共用同一个 settings.json。
#pragma once

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace jsonlite
{

struct Value
{
    enum class Type { Null, Bool, Number, String };

    Type type = Type::Null;
    bool b = false;
    double num = 0.0;
    std::string str;

    static Value make_bool(bool v) { Value r; r.type = Type::Bool; r.b = v; return r; }
    static Value make_num(double v) { Value r; r.type = Type::Number; r.num = v; return r; }
    static Value make_str(std::string v) { Value r; r.type = Type::String; r.str = std::move(v); return r; }

    bool as_bool(bool def = false) const { return type == Type::Bool ? b : def; }
    double as_num(double def = 0.0) const { return type == Type::Number ? num : def; }
    int as_int(int def = 0) const
    {
        return type == Type::Number ? static_cast<int>(std::llround(num)) : def;
    }
    std::string as_str(std::string const& def = {}) const
    {
        return type == Type::String ? str : def;
    }
};

using Object = std::unordered_map<std::string, Value>;

namespace detail
{

inline void skip_ws(std::string const& s, size_t& i)
{
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n'))
    {
        ++i;
    }
}

// 把 \uXXXX 转成 UTF-8
inline void append_utf8(std::string& out, uint32_t cp)
{
    if (cp < 0x80)
    {
        out.push_back(static_cast<char>(cp));
    }
    else if (cp < 0x800)
    {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    else if (cp < 0x10000)
    {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    else
    {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

inline std::string parse_string(std::string const& s, size_t& i)
{
    std::string out;
    if (i >= s.size() || s[i] != '"')
    {
        return out;
    }
    ++i;
    while (i < s.size())
    {
        char c = s[i++];
        if (c == '"')
        {
            break;
        }
        if (c != '\\')
        {
            out.push_back(c);
            continue;
        }
        if (i >= s.size())
        {
            break;
        }
        char e = s[i++];
        switch (e)
        {
        case '"': out.push_back('"'); break;
        case '\\': out.push_back('\\'); break;
        case '/': out.push_back('/'); break;
        case 'b': out.push_back('\b'); break;
        case 'f': out.push_back('\f'); break;
        case 'n': out.push_back('\n'); break;
        case 'r': out.push_back('\r'); break;
        case 't': out.push_back('\t'); break;
        case 'u':
        {
            if (i + 4 <= s.size())
            {
                uint32_t cp = 0;
                for (int k = 0; k < 4; ++k)
                {
                    char h = s[i + k];
                    cp <<= 4;
                    if (h >= '0' && h <= '9') { cp |= static_cast<uint32_t>(h - '0'); }
                    else if (h >= 'a' && h <= 'f') { cp |= static_cast<uint32_t>(h - 'a' + 10); }
                    else if (h >= 'A' && h <= 'F') { cp |= static_cast<uint32_t>(h - 'A' + 10); }
                }
                i += 4;
                append_utf8(out, cp);
            }
            break;
        }
        default: out.push_back(e); break;
        }
    }
    return out;
}

inline Value parse_value(std::string const& s, size_t& i)
{
    skip_ws(s, i);
    if (i >= s.size())
    {
        return Value{};
    }
    char c = s[i];
    if (c == '"')
    {
        return Value::make_str(parse_string(s, i));
    }
    if (c == 't' && s.compare(i, 4, "true") == 0) { i += 4; return Value::make_bool(true); }
    if (c == 'f' && s.compare(i, 5, "false") == 0) { i += 5; return Value::make_bool(false); }
    if (c == 'n' && s.compare(i, 4, "null") == 0) { i += 4; return Value{}; }
    // 数字
    size_t start = i;
    if (s[i] == '-' || s[i] == '+')
    {
        ++i;
    }
    while (i < s.size() && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.' || s[i] == 'e'
                            || s[i] == 'E' || s[i] == '-' || s[i] == '+'))
    {
        ++i;
    }
    if (i > start)
    {
        try
        {
            return Value::make_num(std::stod(s.substr(start, i - start)));
        }
        catch (...)
        {
            return Value{};
        }
    }
    // 不认识的东西：跳过一个字符，避免死循环
    ++i;
    return Value{};
}

// 跳过数组 / 嵌套对象（本场景用不到，但文件里可能有）
inline void skip_container(std::string const& s, size_t& i)
{
    int depth = 0;
    while (i < s.size())
    {
        char c = s[i];
        if (c == '[' || c == '{') { ++depth; ++i; continue; }
        if (c == ']' || c == '}')
        {
            ++i;
            if (--depth <= 0) { return; }
            continue;
        }
        if (c == '"') { parse_string(s, i); continue; }
        ++i;
    }
}

inline std::string escape(std::string const& s)
{
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s)
    {
        switch (c)
        {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20)
            {
                char buf[8]{};
                snprintf(buf, sizeof(buf), "\\u%04X", static_cast<unsigned char>(c));
                out += buf;
            }
            else
            {
                out.push_back(c);
            }
        }
    }
    return out;
}

inline std::string format_number(double v)
{
    if (std::fabs(v - std::round(v)) < 1e-9)
    {
        char buf[32]{};
        snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(std::llround(v)));
        return buf;
    }
    char buf[64]{};
    snprintf(buf, sizeof(buf), "%.6g", v);
    return buf;
}

}  // namespace detail

// 解析扁平对象。解析失败的项静默跳过，尽量把能读的读出来。
inline Object parse(std::string const& text)
{
    Object obj;
    size_t i = 0;
    detail::skip_ws(text, i);
    if (i >= text.size() || text[i] != '{')
    {
        return obj;
    }
    ++i;
    while (i < text.size())
    {
        detail::skip_ws(text, i);
        if (i >= text.size() || text[i] == '}') { break; }
        if (text[i] == ',') { ++i; continue; }
        if (text[i] != '"') { ++i; continue; }
        auto key = detail::parse_string(text, i);
        detail::skip_ws(text, i);
        if (i >= text.size() || text[i] != ':') { continue; }
        ++i;
        detail::skip_ws(text, i);
        if (i < text.size() && (text[i] == '{' || text[i] == '['))
        {
            detail::skip_container(text, i);   // 嵌套结构跳过
            continue;
        }
        obj[key] = detail::parse_value(text, i);
    }
    return obj;
}

// 序列化成两空格缩进的 JSON，和一个字段过滤表（用于保持字段顺序）
inline std::string dump(Object const& obj,
                        std::vector<std::string> const& order = {})
{
    std::string out = "{\n";
    bool first = true;
    auto emit = [&](std::string const& k, Value const& v)
    {
        if (!first) { out += ",\n"; }
        first = false;
        out += "  \"" + detail::escape(k) + "\": ";
        switch (v.type)
        {
        case Value::Type::Bool: out += v.b ? "true" : "false"; break;
        case Value::Type::Number: out += detail::format_number(v.num); break;
        case Value::Type::String: out += "\"" + detail::escape(v.str) + "\""; break;
        default: out += "null"; break;
        }
    };
    for (auto const& k : order)
    {
        auto it = obj.find(k);
        if (it != obj.end()) { emit(it->first, it->second); }
    }
    for (auto const& kv : obj)
    {
        bool already = false;
        for (auto const& k : order)
        {
            if (k == kv.first) { already = true; break; }
        }
        if (!already) { emit(kv.first, kv.second); }
    }
    out += "\n}\n";
    return out;
}

// UTF-8 <-> UTF-16 互转（C++ 用 UTF-8，Win32 用 UTF-16）
inline std::string narrow(std::wstring_view w)
{
    if (w.empty()) { return {}; }
    int n = ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
                                 nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
                          s.data(), n, nullptr, nullptr);
    return s;
}

inline std::wstring widen(std::string_view s)
{
    if (s.empty()) { return {}; }
    int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

}  // namespace jsonlite
