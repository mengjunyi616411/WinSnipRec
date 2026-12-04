// settings_page.h —— 设置页：7 个分组、32 条设置行
//
// 结构和 Python 版的 winsnip/ui/settings_dialog.py 一一对应：
// 外观 / 更新 / 录制 / 音频 / 保存位置 / 快捷键 / 开发者
//
// 返回 ctl::Page（WinRT 类型本身），不用自定义 runtime class ——
// 那样不需要 winrt::make，也不用写 IDL。
#pragma once

#include "ui.h"

namespace app
{

inline ui::ctl::Page MakeSettingsPage()
{
    auto c = ui::theme::dark();   // 先固定暗色，和 win11_dark 调色板对齐
    auto fg1 = ui::Brush(c.text_primary);
    auto fg2 = ui::Brush(c.text_secondary);
    auto divider = ui::Brush(c.separator);
    auto cardBg = ui::Brush(c.card_bg);
    auto cardBorder = ui::Brush(c.separator);

    auto root = ui::ctl::StackPanel();
    root.Padding({ ui::theme::space_24, ui::theme::space_24,
                   ui::theme::space_24, ui::theme::space_32 });
    root.Spacing(ui::theme::space_4);

    auto heading = ui::Title(L"设置");
    heading.Foreground(fg1);
    heading.Margin({ 0, 0, 0, ui::theme::space_16 });
    root.Children().Append(heading);

    // ---------------- 外观 ----------------
    root.Children().Append(ui::SectionHeader(L"外观", fg1));
    {
        auto box = ui::ctl::StackPanel();

        box.Children().Append(ui::MakeSettingRow(
            L"界面语言", L"切换后立即生效，无需重启",
            ui::MakeCombo({ L"跟随系统", L"简体中文", L"繁體中文", L"English", L"日本語" }, 0),
            fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"主题", L"浅色或深色外观，默认跟随 Windows 设置",
            ui::MakeCombo({ L"跟随系统", L"浅色", L"深色" }, 2),
            fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"界面风格", L"窗口圆角、材质与标题栏按钮的样式",
            ui::MakeCombo({ L"Windows 11", L"Windows 10" }, 0),
            fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"背景材质", L"本机实测不支持系统实时模糊（已自动回退到壁纸材质）",
            ui::MakeCombo({ L"自动", L"Mica", L"Acrylic", L"纯色" }, 0),
            fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"最小化到系统托盘", L"关闭窗口时继续在后台运行，可随时用快捷键唤起",
            ui::MakeToggle(false), fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"录制完成后打开文件夹", L"结束时自动在资源管理器中定位文件",
            ui::MakeToggle(false), fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"界面动画", L"启动动画、窗口淡入与滑动效果",
            ui::MakeToggle(true), fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"最小化动画", L"跟随系统：系统报告可播就用原生；原生播不出来时改「自绘」",
            ui::MakeCombo({ L"跟随系统", L"强制原生", L"自绘（带动画）" }, 0),
            fg1, fg2, divider).root);

        root.Children().Append(ui::Card(box, cardBg, cardBorder));
    }

    // [DEBUG] 其余分组暂时关掉，二分定位崩溃
#ifndef ITEST_GROUP
#define ITEST_GROUP 5
#endif
#if ITEST_GROUP >= 1
    // ---------------- 更新 ----------------
    root.Children().Append(ui::SectionHeader(L"更新", fg1));
    {
        auto box = ui::ctl::StackPanel();

        box.Children().Append(ui::MakeSettingRow(
            L"更新通道", L"稳定版只收正式发布；预览版会提前收到测试版本",
            ui::MakeCombo({ L"稳定版", L"预览版" }, 0),
            fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"下载镜像", L"GitHub 下载加速前缀，留空则直连",
            ui::MakeButton(L"ghfast.top"), fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"网络代理", L"留空跟随 Windows 系统代理；direct 强制直连",
            ui::MakeButton(L"跟随系统"), fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"检查更新", L"尚未检查",
            ui::MakeButton(L"立即检查", true), fg1, fg2, divider).root);

        root.Children().Append(ui::Card(box, cardBg, cardBorder));
    }

#endif
#if ITEST_GROUP >= 2
#endif
#if ITEST_GROUP >= 2
    // ---------------- 录制 ----------------
    root.Children().Append(ui::SectionHeader(L"录制", fg1));
    {
        auto box = ui::ctl::StackPanel();

        box.Children().Append(ui::MakeSettingRow(
            L"帧率", L"60 fps 更顺滑，30 fps 体积更小",
            ui::MakeCombo({ L"15 fps", L"24 fps", L"30 fps", L"60 fps" }, 3),
            fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"画质", L"CRF 越低越清晰，文件越大",
            ui::MakeCombo({ L"高（CRF 18）", L"中（CRF 23）", L"低（CRF 28）" }, 1),
            fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"录制鼠标光标", L"录屏时把鼠标指针画进画面",
            ui::MakeToggle(true), fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"开始前倒计时", L"选好区域后先倒数几秒再开始录",
            ui::MakeCombo({ L"不倒数", L"3 秒", L"5 秒", L"10 秒" }, 1),
            fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"录制系统声音", L"需要系统里有可用的立体声混音设备",
            ui::MakeToggle(false), fg1, fg2, divider).root);

        root.Children().Append(ui::Card(box, cardBg, cardBorder));
    }

#endif
#if ITEST_GROUP >= 3
    // ---------------- 音频 ----------------
    root.Children().Append(ui::SectionHeader(L"音频", fg1));
    {
        auto box = ui::ctl::StackPanel();

        box.Children().Append(ui::MakeSettingRow(
            L"麦克风", L"录屏时同时录入麦克风",
            ui::MakeToggle(false), fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"麦克风设备", L"留空使用系统默认设备",
            ui::MakeCombo({ L"系统默认", L"（未检测到设备）" }, 0),
            fg1, fg2, divider).root);

        root.Children().Append(ui::Card(box, cardBg, cardBorder));
    }

#endif
#if ITEST_GROUP >= 4
    // ---------------- 保存位置 ----------------
    root.Children().Append(ui::SectionHeader(L"保存位置", fg1));
    {
        auto box = ui::ctl::StackPanel();

        box.Children().Append(ui::MakeSettingRow(
            L"视频目录", L"C:\\Users\\…\\Videos\\录制",
            ui::MakeButton(L"更改…"), fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"图片目录", L"C:\\Users\\…\\Pictures\\截图",
            ui::MakeButton(L"更改…"), fg1, fg2, divider).root);

        root.Children().Append(ui::Card(box, cardBg, cardBorder));
    }

#endif
#if ITEST_GROUP >= 5
    // ---------------- 快捷键 ----------------
    root.Children().Append(ui::SectionHeader(L"快捷键", fg1));
    {
        auto box = ui::ctl::StackPanel();

        box.Children().Append(ui::MakeSettingRow(
            L"截图", L"任意界面按下即开始框选",
            ui::MakeButton(L"Ctrl+Alt+S"), fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"录屏", L"任意界面按下即开始框选",
            ui::MakeButton(L"Ctrl+Shift+R"), fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"暂停 / 继续", L"录制过程中生效",
            ui::MakeButton(L"Ctrl+Alt+P"), fg1, fg2, divider).root);

        box.Children().Append(ui::MakeSettingRow(
            L"停止", L"录制过程中生效",
            ui::MakeButton(L"Ctrl+Alt+Q"), fg1, fg2, divider).root);

        root.Children().Append(ui::Card(box, cardBg, cardBorder));
    }

#endif

    auto scroll = ui::ctl::ScrollViewer();
    scroll.Content(root);
    scroll.VerticalScrollBarVisibility(ui::ctl::ScrollBarVisibility::Auto);
    scroll.HorizontalScrollMode(ui::ctl::ScrollMode::Disabled);
    scroll.HorizontalScrollBarVisibility(ui::ctl::ScrollBarVisibility::Disabled);

    auto page = ui::ctl::Page();
    page.Background(ui::Brush(c.window_bg));
    page.Content(scroll);
    return page;
}

}  // namespace app
