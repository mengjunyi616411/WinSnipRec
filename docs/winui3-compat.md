# WinUI 3 / Fluent 2 规范对照表

这份文档记录本项目（PySide6 实现）与 **WinUI 3 / Fluent 2** 设计规范的差量。

## 为什么是这个方案

最初的目标是「用 C++/WinUI 3 重写整个 UI」。实测这台机器上装不了工具链：

| 需要的组件 | 状态 |
|---|---|
| Visual Studio Build Tools 2022 | 装不上（4 种参数组合全部卡在 `vs_setup_bootstrapper` 的认证环节） |
| MSVC `cl.exe` | 无 |
| CMake / Ninja / MSBuild | 无 |
| Windows SDK 10 | 无 |
| .NET SDK（WinUI 3 也支持 C#） | 无（只有 runtime） |

所以改为**把 WinUI 3 的视觉规范逐项落到现有 PySide6 代码里**：
- 零工具链依赖，今天的构建链就能出包
- 现有的自绘动画（幽灵窗口最小化、下拉模糊弹出、Toast）全部保留 ——
  这些用 XAML 动画反而做不到同样效果
- 用户看到的配色、圆角、字号、控件尺寸与 WinUI 3 一致

## 已对齐的部分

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

### 新增的规范常量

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

新代码请引用这些常量，不要写字面量。

## 有意保留差异的部分

### 配色

`Palette` 里的具体色值**没有**全部改成 Fluent 的原始 token，原因：

1. 用户明确要求过 `window_bg = "#2C2C2C"`（「在 win11 风格下，设置里的黑要改成这种黑」）
2. accent 取自系统当前色（`DwmGetColorizationColor`），本身就是 WinUI 的做法
3. 改色值会牵动所有自绘控件，而现有观感已经在多轮迭代中确认过

### 动画

以下动画用 Qt 自绘实现，**不打算**换 XAML：

- 幽灵窗口最小化（`_MinimizeGhost`）
- 下拉弹出（纯淡入 + 固定几何）
- Toast 进出
- 搜索框吸附与行过滤动画

WinUI 3 的 `ConnectedAnimation` / `Implicit.Show` 做不到这些效果，
而且 XAML 动画在 125% DPI 下反而不如自绘可控。

### 材质

Mica 用 `DwmSetWindowAttribute(DWMWA_SYSTEMBACKDROP_TYPE)` 走系统原生；
本机（虚拟显示器）不生效时回退到壁纸材质 —— 这一点两边一致。

## 如果以后能装上工具链

按这个顺序推进混合架构：

1. `winsnip-winui/` 里已有 `nuget.config`（缓存指向 `E:\nuget`）和 `pch.h`
2. 用 `Microsoft.WindowsAppSDK` + C++/WinRT 搭一个能跑的空壳窗口
3. 逐步把设置页 / 主窗口搬过去，录制核心保持 Python 子进程
4. 通过命名管道做 IPC

现在卡在第 0 步（装不上 VS Build Tools）。
