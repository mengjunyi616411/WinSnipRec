# WinUI 3 / Fluent 2 规范对照表

这份文档记录本项目与 **WinUI 3 / Fluent 2** 设计规范的差量，
以及两个实现（PySide6 主线和 C++/WinUI 3 原型线）的关系。

---

## 现在的状态：两条线都在

| | PySide6 主线 | C++/WinUI 3 原型线 |
|---|---|---|
| 位置 | `winsnip/` | `winsnip-winui/` |
| 界面 | Qt 自绘，按 WinUI 3 规范对齐 | 真 WinUI 3，纯代码构建（无 XAML） |
| 录制核心 | `winsnip/core/`（mss + ffmpeg 管道） | 调 Python 服务（命名管道 IPC） |
| 打包 | PyInstaller + Inno Setup，已有 1.4.x / 1.5.0-beta 系列 | 只有 `shell.exe` + 29 个运行时 dll |
| 成熟度 | 可直接发布 | 骨架跑通，功能齐全但没打包 |

**两条线共用同一份 `%APPDATA%\WinSnipRec\settings.json`** —— 字段名、默认值、
取值域完全一致，在任意一边改都能被另一边读到（实测双向）。

---

## 工具链：已经装上了

最初的目标是「用 C++/WinUI 3 重写整个 UI」，当时卡在装不上工具链。
现在这一步已经过了，**但没有用 VS Installer**：

| 组件 | 状态 | 实际做法 |
|---|---|---|
| VS Build Tools 2022 | ✗ 装不上 | `vs_setup_bootstrapper` 卡在 `Microsoft.Identity.Client` 认证，4 种参数组合全部静默退出 |
| MSVC `cl.exe` | ✓ 14.44.35207 | **解压 VS Build Tools 的 29 个 vsix** 到 `E:\VS2022\BuildTools` |
| Windows SDK 10 | ✓ 10.0.26100.0 | **`msiexec /a` 解包 26 个 msi** 到 `E:\WindowsKits\10` |
| C++/WinRT 投影 | ✓ 3.1 | `cppwinrt.exe` 从 28 个 winmd 生成 1618 个头 |
| WindowsAppSDK | ✓ 1.8 | NuGet 包（Base/Foundation/InteractiveExperiences/WinUI/Runtime） |
| CMake / Ninja / MSBuild | ✗ 仍然没有 | 用 `build.bat` 直接调 `cl` |
| .NET SDK | ✗ 仍然没有 | 不需要 —— `XamlCompiler.exe` 跑在系统自带 .NET Framework 4.7.2 上 |

细节见 `docs/winui3-toolchain.md`。

---

## C++ 原型线做到了哪一步

```
自建导航（绕开 NavigationView）        ✓  4 项，稳定 120 秒
设置页 6 组 28 控件                   ✓  改完立即写盘，与 Python 版双向兼容
框选 + 抓屏 + 存 PNG                  ✓  实测 44.2 KB PNG，内容正确
框选 + 录 H.264 MP4                   ✓  实测 180 帧 / 6 秒，ffmpeg 校验通过
命名管道 IPC                          ✓  start/status/stop/pause/resume 全通
全局热键                              ✓  RegisterHotKey + 独立线程
托盘图标 + 右键菜单                   ✓  Shell_NotifyIcon
托盘最小化                            ✓  AppWindow.Closing 拦截
原生输入框                            ✓  CreateWindowExW + EDIT
页面淡入动效                          ✓  DispatcherQueueTimer 分拍改 Opacity
XAML → C++ 代码                       ✓  0 错误 0 警告
XAML → .xbf                           ✗  环境写权限堵住（见下）
端到端自检                            ✓  11 项全通过，退出码 0
```

**踩到的坑全部记在 `docs/winui3-gotchas.md`**（十节，都是实测出来的）。
最重要的一条：**`NavigationView` / `ctl::Button` / `ctl::TextBox` 在 unpackaged
纯代码 C++ 里都会崩**，因为它们的模板依赖 `XamlControlsResources`，而纯代码
没有干净的加载时机。全部改自绘。

---

## 已对齐的部分（PySide6 主线）

### 圆角（`winsnip/theme.py`）

| 常量 | 旧值 | 新值 | WinUI 3 规范 |
|---|---|---|---|
| `RADIUS_WINDOW` | 8 | 8 | 8 ✓ |
| `RADIUS_CONTROL` | 5 | **4** | 4 |
| `RADIUS_FLYOUT` | 8 | 8 | 8 ✓ |
| `radius_caption` | 5 | **4** | 4 |

### 控件尺寸

| 控件 | 旧值 | 新值 | WinUI 3 规范 |
|---|---|---|---|
| 标准按钮 / 下拉 / 输入框 | 36 | **32** | 32 |
| 强调按钮 | — | 40 | 40 |
| ToggleSwitch | 44×26 | **40×20** | 40×20 |
| 列表项 | — | 40 | 40 |

### 规范常量

```python
# 间距：一律 4 的倍数
SPACE_2 / SPACE_4 / SPACE_8 / SPACE_12 / SPACE_16 / SPACE_20 / SPACE_24 / SPACE_32

# 字号：WinUI 的六档
FONT_CAPTION = 12      # Caption
FONT_BODY = 14         # Body / Body Strong
FONT_SUBTITLE = 20     # Subtitle
FONT_TITLE = 28        # Title
FONT_TITLE_LARGE = 40  # Title Large
FONT_DISPLAY = 68      # Display

# 控件
CONTROL_HEIGHT = 32
CONTROL_HEIGHT_LARGE = 40
LIST_ITEM_HEIGHT = 40

# 图标
ICON_SMALL = 16 / ICON_STANDARD = 20 / ICON_LARGE = 24 / ICON_HERO = 32
```

**新代码请引用这些常量，不要写字面量。**

### 这一轮清掉的硬编码

`settings_dialog.py`（导入前没引常量，全是裸数字）：

| 位置 | 原来 | 现在 |
|---|---|---|
| `_Row` 内边距 | `setContentsMargins(0, 8, 0, 8)` | `(0, SPACE_8, 0, SPACE_8)` |
| `_Row` 横向间距 | `setSpacing(16)` | `SPACE_16` |
| `_Row` 文字行距 | `setSpacing(2)` | `SPACE_2` |
| 行标题字号 | `ui_font(14)` | `ui_font(FONT_BODY)` |
| 行副标题 ×3 | `ui_font(12)` | `ui_font(FONT_CAPTION)` |
| 检查更新按钮 ×2 | `setFixedHeight(32)` | `CONTROL_HEIGHT` |

`widgets.py`：

| 位置 | 原来 | 现在 |
|---|---|---|
| `FluentComboBox` 最小高度 | `setMinimumHeight(32)` | `CONTROL_HEIGHT` |
| 导入 | 无 `CONTROL_HEIGHT` | 已加进 `from ..theme import (...)` |

---

## 有意保留差异的部分

### 配色

`Palette` 里的具体色值**没有**全部改成 Fluent 的原始 token，原因：

1. 用户明确要求过 `window_bg = "#2C2C2C"`（「在 win11 风格下，设置里的黑要改成这种黑」）
2. accent 取自系统当前色（`DwmGetColorizationColor`），本身就是 WinUI 的做法
3. 改色值会牵动所有自绘控件，而现有观感已经在多轮迭代中确认过

C++ 原型线的 `theme.h` 里 `dark()` 的 `window_bg` 同样是 `#2C2C2C`，与之一致。

### 动画

以下动画用 Qt 自绘实现，**不打算**换 XAML：

- 幽灵窗口最小化（`_MinimizeGhost`）
- 下拉弹出（纯淡入 + 固定几何）
- Toast 进出
- 搜索框吸附与行过滤动画

WinUI 3 的 `ConnectedAnimation` / `Implicit.Show` 做不到这些效果，
而且 XAML 动画在 125% DPI 下反而不如自绘可控。

C++ 原型线里只有页面切换的淡入，用的是 `DispatcherQueueTimer` 手动改
`Opacity` —— 不用 `Storyboard` 是因为那也要 `XamlControlsResources`。

### 材质

Mica 用 `DwmSetWindowAttribute(DWMWA_SYSTEMBACKDROP_TYPE)` 走系统原生；
本机（虚拟显示器）不生效时回退到壁纸材质 —— 两边一致。

---

## 还没做

| 项 | 说明 |
|---|---|
| **XAML → `.xbf`** | `xamlc.ps1` 现在 0 错误 0 警告，`.g.h` 全生成，`output.json` 也列出 `App.xbf`，但文件不落地。疑与本机 `%TEMP%` 不可写有关（`GenXbf` 可能先写临时文件再搬，失败静默） |
| **C++ 原型打包** | 只有 `shell.exe`，没有安装包 |
| **C++ 原型的功能补齐** | 托盘最小化 / 热键 / 截图 / 录屏都有，但缺全局快捷键的自定义冲突检测、录制中控制条、更新检查 |
| **两条线的合并决策** | 现在两边各自能跑，还没决定最终发布哪个 |

---

## 如果继续往 C++ 那条线推

按这个顺序：

1. ✅ 工具链（`docs/winui3-toolchain.md`）
2. ✅ 能跑的空壳窗口
3. ✅ 自建导航 + 设置页（绕开 NavigationView / Button / TextBox）
4. ✅ 截图页（框选 + BitBlt + WIC）
5. ✅ 录屏页 + 命名管道接 Python 核心
6. ✅ 热键 / 托盘 / 输入框
7. ⬜ 打包（PyInstaller 那一套用不上，得换别的）
8. ⬜ 决定是否停产 PySide6 主线

**关于第 8 步的判断依据**：C++ 线在启动速度、内存占用、原生观感上占优；
PySide6 线在动画自由度、开发速度、生态成熟度上占优。
目前 C++ 线还缺打包和一堆细节，短期内建议**两条线并行**。
