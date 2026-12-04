// ui_state.h —— 跨模块共享的运行时状态
//
// 只有少量数据需要"一处写入、多处读取"：
//   · 热键注册失败的名字（设置页要显示、托盘要提示）
//   · 主窗口的 Window 对象（托盘菜单要唤起它）
//
// 都用文件级 inline 变量，不搞单例类 —— 这个规模用不上。
#pragma once

#include <string>
#include <vector>

#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.Xaml.h>

namespace app
{
namespace state
{

// 主窗口。CreateMainWindow 里赋值，托盘/热键动作里读。
inline winrt::Microsoft::UI::Xaml::Window main_window{ nullptr };

// 注册失败的热键（被别的程序占用之类）。启动时填，设置页显示。
inline std::vector<std::wstring> hotkey_failed;

// 成功注册的热键数 / 总数
inline int hotkey_ok = 0;
inline int hotkey_total = 0;

// 界面动效开关（从 settings 同步过来，页面切换时读）
inline bool motion_enabled = true;

}  // namespace state
}  // namespace app
