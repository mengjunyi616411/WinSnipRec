# WinUI 3 工具链（本机实装）

这台机器上 **VS Installer 装不上**（引导器卡在 `Microsoft.Identity.Client` 认证环节，
4 种参数组合全部静默退出）。所以工具链是从微软的 catalog **直接取包拼出来的**。

## 装了什么，装在哪

| 组件 | 版本 | 位置 | 怎么来的 |
|---|---|---|---|
| MSVC 编译器 | **14.44.35207**（`cl 19.44.35230`） | `E:\VS2022\BuildTools\VC\Tools\MSVC\14.44.35207` | 解压 VS Build Tools 的 29 个 vsix |
| Windows SDK | **10.0.26100.0** | `E:\WindowsKits\10\Windows Kits\10` | `msiexec /a` 解包 26 个 msi |
| C++/WinRT 投影 | **3.1.261203.4** | `_vsdl\winrt`（1618 个头） | `cppwinrt.exe` 从 28 个 winmd 生成 |
| WindowsAppSDK | **2.7.0** | `_vsdl\nuget\microsoft.windowsappsdk.*` | NuGet 包（Base/Foundation/InteractiveExperiences/WinUI/Runtime） |
| 运行时框架包 | **2.7.0.0** | 已注册（`Microsoft.WindowsAppRuntime.2`） | 系统里本来就有 |

合计约 **1.63 GB**（`_vsdl` 部分）。

## 怎么用

```bat
cd winsnip-winui
build.bat app.cpp
out\app.exe
```

`build.bat` 会自动：
1. 设好 `PATH` / `INCLUDE` / `LIB`
2. 用 `cl /std:c++17` 编译
3. 把 29 个 x64 运行时 dll 复制到 `out\`

## 已验证跑通

```
[app] main entered
[app] bootstrap ok
[app] apartment ok, starting Application
[app] window activated
```

窗口标题 `WinSnipRec (C++/WinRT + WinUI 3)`，900×600，Win11 原生标题栏，
`TextBlock` / `Button` / `Tapped` 回调全部正常。

截图见 `docs/screenshots/winui3_window2.png`。

## 踩过的坑（都记在这里，别再踩）

### 1. `OLDNAMES.lib` 找不到 → LNK1104

MSVC 的 `lib\x64` 里没有这个兼容占位库。加 `/NODEFAULTLIB:OLDNAMES` 解决。
`lib /out:` 造不出空库（它会报"没有输入文件"）。

### 2. `Mismatched C++/WinRT headers` → C2338

SDK 自带的 `Include\10.0.26100.0\cppwinrt\winrt\base.h` 版本和
`cppwinrt.exe 3.1` 生成的头不一致。

**解决**：`INCLUDE` 里**不要**加 `%KITS%\Include\%SDKV%\cppwinrt`，
只用 `_vsdl` 下自己生成的投影（`Windows.Foundation.h` 等基础头也一起生成了）。

### 3. `Click` 的 `auto` 返回类型顺序问题 → C3779

`IButtonBase<Button>::Click` 在 `Controls.Primitives.0.h` 里，
C++/WinRT 生成的 `auto` 返回函数在模板实例化顺序上有坑。

**解决**：先 `#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>` 再 include `Controls.h`，
并把 `Click` 换成 `Tapped`。`FontWeights::SemiBold()` 同样问题，改成 `FontWeight{ 600 }`。

### 4. `0xC000007B`（INVALID_IMAGE_FORMAT）

复制了 **ARM64** 版的 `Microsoft.WindowsAppRuntime.Bootstrap.dll`。
NuGet 包的 `runtimes\` 下 arm64 / arm64ec / x86 / **x64** 四份并列，
按字母序 arm64 排最前，`$list[0]` 就中招了。

**解决**：只用 `runtimes\win-x64\native\` 那一份。

### 5. Python / cppwinrt 写不了 E 盘

`os.makedirs("E:\\VS2022\\...")` 直接 `PermissionError`，但 PowerShell 可以。
所以流程是：**生成到项目目录 → 用 PowerShell 复制到 E 盘**。

## 没做的事

- **XAML**：`WindowsAppSDK.WinUI` 的 `tools\` 里带了 `Microsoft.UI.Xaml.Markup.Compiler`，
  但它是 **MSBuild task**，而本机没有 MSBuild。现在界面是**纯 C++ 代码构建**
  （`ctl::StackPanel` / `TextBlock` / `Button`），不依赖 XAML 编译。
- **MSBuild**：同样缺。CMake 也没有。构建全靠 `build.bat` 直接调 `cl`。
- **整个 WinSnipRec 搬到 C++/WinUI 3**：还没开始。`app.cpp` 是最小验证程序。
  真要搬，按 `docs/winui3-compat.md` 里的混合架构走（UI 用 C++，录制核心留 Python 子进程）。
