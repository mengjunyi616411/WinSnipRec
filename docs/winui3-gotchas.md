# WinUI 3 unpackaged 纯 C++ 踩坑清单

这份文档记录的是**这一台机器、这个工具链**上，`C:\...\WinSnipRec\winsnip-winui\`
里那套纯 C++/WinRT + WinUI 3 代码实际踩到的坑。

背景前提：**没有 MSBuild、没有 XAML**。界面全靠代码建（`ctl::Grid` 那一套），
编译器直接调 `cl.exe`（见 `build.bat`）。这个前提决定了下面一大半问题。

---

## 一、控件模板依赖 XamlControlsResources（最大的坑）

### 现象

控件能**建出来**，窗口也能显示，但十几秒后进程在 `0xC0000005` 崩掉，
退出码为空，Windows 事件日志里：

```
出错应用程序名称： shell.exe
异常代码： 0xc0000005
错误偏移： 0x000000000000fe53
```

更麻烦的是：**不挂 `UnhandledException` 的话什么都看不到**，
或者只看到一句：

```
0x802B000A Cannot find a Resource with the Name/Key TabViewButtonBackground
0x802B000A Cannot find a Resource with the Name/Key ControlCornerRadius
```

### 根因

WinUI 3 的控件默认样式全部来自 `XamlControlsResources`（编译在
`Microsoft.UI.Xaml.Controls.dll` 里的 `generic.xaml` / `themeresources.xaml`）。
XAML 项目靠 `App.xaml` 的 `<Application.Resources>` 在**编译期**把它并进去；
纯代码项目没有等价时机：

| 尝试位置 | 结果 |
|---|---|
| `App` 构造函数里 `Resources()` | 抛 `0x8000FFFF (E_UNEXPECTED)` —— XAML 运行时还没建好 `Application.Resources` |
| `OnLaunched` 里 `MergedDictionaries().Append(XamlControlsResources{})` | 太晚 —— 控件模板已经用旧字典解析过了 |
| 无条件 append 一份（不判断"已有就跳过"） | 仍缺资源；`Application` 默认那份不完整，判断会被误判 |

### 实测受影响 / 不受影响的控件

| 控件 | 结果 |
|---|---|
| `NavigationView` | ✗ 崩（缺 `AcrylicBackgroundFillColorDefaultBrush`） |
| `ctl::Button` | ✗ 崩 |
| `ctl::TextBox` | ✗ 崩（`0x80004005`） |
| `ctl::Grid` / `StackPanel` / `Border` / `Rectangle` | ✓ 正常 |
| `ctl::TextBlock` | ✓ 正常 |
| `ctl::FontIcon` | ✓ 正常 |
| `ctl::ScrollViewer` | ✓ 正常 |
| `ctl::ComboBox` | ✓ 正常 |
| `ctl::ToggleSwitch` | ✓ 正常 |
| `shapes::Rectangle` | ✓ 正常 |

### 解法：全部自绘

```
NavigationView  →  Grid + Border + TextBlock + FontIcon + Rectangle（见 nav.h）
ctl::Button     →  Border + TextBlock + Tapped（见 ui.h 的 MakeButton）
ctl::TextBox    →  CreateWindowExW + EDIT + BUTTON 原生输入框（见 input_box.h）
```

自绘版本已验证：默认页 / 设置页各连续跑 **120 秒**，内存平稳（83→88 MB、82→92 MB）。

### 排查手法（重要）

**必挂 `UnhandledException`**，否则崩溃完全没线索：

```cpp
App()
{
    UnhandledException([](auto const&,
                          winrt::Microsoft::UI::Xaml::UnhandledExceptionEventArgs const& e)
    {
        printf("[shell] UNHANDLED 0x%08X %ls\n",
               static_cast<unsigned>(e.Exception()), e.Message().c_str());
        fflush(stdout);
    });
}
```

注意它**只能抓 XAML 线程的托管异常**。真正的 access violation 抓不到，
那时要靠事件日志 + map 文件（见第六节）。

---

## 二、窗口 15 秒后自己消失

### 现象

窗口显示十几秒后自己关掉，退出码为空，日志里只有正常那几行。

### 根因

`App` 实例没人持有。`winrt::make<App>()` 的返回值如果直接丢掉：

```cpp
Application::Start([](auto&&) {
    winrt::make<App>();          // ← 返回值丢了，引用计数归零后 GC 回收
});
```

`App` 被回收 → `OnLaunched` 里建的窗口跟着销毁。

### 解法

```cpp
winrt::Microsoft::UI::Xaml::Application g_app{ nullptr };   // 文件级全局
...
Application::Start([](auto&&) {
    g_app = winrt::make<App>().as<winrt::Microsoft::UI::Xaml::Application>();
});
```

**注意**：`winrt::com_ptr<App>` 不行 —— `make<App>()` 返回的是 `Application`
基类投影，`com_ptr<App>` 编译不过（`binary '=' : no operator found`）。

---

## 三、PointerEntered / PointerExited 里改 Background = 死循环

### 现象

内存爆炸：63 MB → 102 → **289 MB**，然后 `0xC0000005` 崩。

### 根因

```cpp
b.PointerEntered([b, hb](auto const&, auto const&) { b.Background(hb); });
b.PointerExited ([b, nb](auto const&, auto const&) { b.Background(nb); });
```

改 `Background` 让元素的命中测试失效 → 触发 `PointerExited`（恢复背景）→
背景恢复后又能命中 → 触发 `PointerEntered` → …… 无限循环，
每轮都新建一个 `SolidColorBrush`。

### 解法

指针事件里**不要同步改 `Background`**。要做悬停效果用
`VisualStateManager`，或者 `PointerMoved` + 时间节流。

本轮直接把悬停效果去掉了 —— 功能不受影响。

---

## 四、悬空指针：lambda 长期持有局部变量的地址

### 现象

随机 25~50 秒崩，内存**平直**也崩。事件日志：

```
异常代码 0xc0000005
出错模块 shell.exe
错误偏移 0x000000000002a083
```

### 定位

用 map 文件换算（见第六节）得到：

```
崩溃 VA   0x14002A083
符号      winrt::impl::try_as_with_reason<Microsoft::UI::Xaml::UIElement, ...>
符号地址  0x14002A030（差 0x53 字节）
```

### 根因

```cpp
std::vector<Entry> entries;        // 局部变量
state->entries = &entries;         // 把地址存进被 lambda 长期持有的 state
```

`select` 那个 lambda 被每个导航项的 `Tapped` 事件长期持有，
`CreateMainWindowImpl` 返回后 `entries` 已销毁，`state->entries` 就是悬空指针。

### 解法

```cpp
auto entries = std::make_shared<std::vector<Entry>>();
state->entries = entries;          // shared_ptr 而不是裸指针
```

**修完后默认页和设置页各跑 120 秒稳定。** 这是本轮最后一个真崩溃。

---

## 五、命名空间与 include 顺序

| 写错 | 正确 |
|---|---|
| `ctl::TextWrapping` | `xaml::TextWrapping` |
| `ctl::GridLength` / `ctl::GridUnitType` | `xaml::GridLength` / `xaml::GridUnitType` |
| `ctl::Style` | `xaml::Style` |
| `ctl::Rectangle` | `shapes::Rectangle`（`Microsoft::UI::Xaml::Shapes`） |
| `ctl::Thickness` | `xaml::Thickness` |

**`IVector<T>::Append` 报 `C3779`**（`auto` 返回不能被用在其定义之前）：

```
C3779: consume_Windows_Foundation_Collections_IVector<...>::Append:
a function that returns 'auto' cannot be used before it is defined
```

→ 加 `#include <winrt/Windows.Foundation.Collections.h>`。

**`FontWeights::SemiBold()` 报 `C3779`** → 用 `FontWeight{ 600 }` 字面量。
**`Button::Click` 报 `C3779`** → 换 `Tapped`。

---

## 六、崩溃定位：用 map 文件，不需要 WinDbg

`build.bat` 已经加了 `/Zi /DEBUG /MAP`。

```powershell
# 1. 崩了之后读事件日志拿偏移
Get-WinEvent -FilterHashtable @{LogName='Application'; Id=1000; StartTime=(Get-Date).AddMinutes(-5)} |
  Where-Object { $_.Message -match "shell\.exe" } |
  ForEach-Object { $_.Message -split "`n" | Where-Object { $_ -match "错误偏移|异常代码" } }

# 2. 换算：VA = 0x140000000 + 偏移
# 3. 在 shell.map 里找最接近的符号
$map = Get-Content winsnip-winui\out\shell.map
# 每行形如：
#   0001:00029030  <改编的符号名>  000000014002a030  f  i  shell.obj
# 取第 3 列的地址，找 <= VA 里最大的那个
```

注意：事件日志里的「错误偏移」是 **RVA**，`dumpbin /disasm` 里对不上，
不用试。

**WER LocalDumps 在本机没接住**（配了 `HKLM\SOFTWARE\Microsoft\Windows\
Windows Error Reporting\LocalDumps\shell.exe`，`DumpType=2`，
崩溃时不生成 dump）；Windows SDK 里也没有 `cdb.exe`。所以 map 文件是这里
最实用的手段。

---

## 七、XAML 编译（xamlc.ps1）

`WindowsAppSDK` 的 WinUI 包里带了**独立的** `tools\net472\XamlCompiler.exe`
（2.4 MB，跑在系统自带 .NET Framework 4.7.2 上），输入输出都是 JSON，
**不依赖 MSBuild**。

字段格式从 `build\Microsoft.UI.Xaml.Markup.Compiler.interop.targets` 的
`<CompileXaml>` 任务反推。这些是踩出来的：

| 字段 | 约束 | 不遵守的报错 |
|---|---|---|
| `Language` | 只认 `"C++"` | `'Cpp' / 'CppWinRT' / 'CSharp' / 'CX' is not supported` |
| `IsPass1` | `true`（C++/WinRT 只要 pass1） | pass2 要 `LocalAssembly`（已编译程序集） |
| `XamlApplications` | `[{ItemSpec: <绝对路径>}]` | 相对路径报 `值不能为 null。参数名: path1` |
| 布尔字段 | 真布尔，不是字符串 | `The JSON value could not be converted to System.Boolean` |
| `ReferenceAssemblies` | **两类 winmd 都要** | 只给 union metadata 报 `Type universe cannot resolve assembly: Windows.Foundation.FoundationContract` |
| `GenXbfPath` | **目录**，不是 dll 路径 | `WMC9999 值不能为 null。参数名: outputFileName` |
| `SavedStateFile` | 要传 `XamlSaveStateFile.xml` | 同上 |
| `intermediatexaml\` | 子目录要先建好 | `XamlIntermediateAssembly` 没地方放 |

### `Windows.winmd` 必须是完整版

这个坑很隐蔽：`Windows.winmd` 有两个来源，**大小差 42 倍**：

```
%SDK%\UnionMetadata\10.0.26100.0\Windows.winmd     7277 KB   ← 要这个
%SDK%\References\10.0.26100.0\<某个 contract>\...   170 KB   ← 不够
```

用 170 KB 那个会报：

```
cppwinrt: error Type 'Windows.Foundation.Point' could not be found
```

### 当前状态

```
退出码 0，0 错误 0 警告
生成：App.g.h / XamlBindingInfo.g.h / XamlTypeInfo.g.h /
      XamlTypeInfo.Impl.g.cpp / XamlLibMetadataProvider.g.cpp
output.json 的 GeneratedXbfFiles 也列出了 generated\App.xbf
```

**但 `.xbf` 文件不落地** —— 日志里 `perfXC_WriteFilesToDisk` 只花 4ms，
之后 `perfXC_EndPass1`，无任何报错。试过 `GenXbfPath` 指向
`tools` / `tools\x64` / 带尾斜杠，都是 0 个 xbf。

怀疑与本机 `%TEMP%` 不可写有关（见下一节），`GenXbf` 可能要先写临时文件
再搬，失败静默。**实际运行环境应该不受此限，但这里没法验证。**

---

## 八、本运行环境的写权限限制

**这一条是环境特性，不是代码问题**，但排查时极其误导。

`shell.exe`（以及任何由它启动的进程）写 `%APPDATA%`、`%TEMP%` 都失败：

```cpp
CreateFileW(..., GENERIC_WRITE, ...)  →  INVALID_HANDLE_VALUE, err=5
                                        (ERROR_ACCESS_DENIED)
```

但：

| 谁 | 能写 `%APPDATA%` / `%TEMP%` |
|---|---|
| `pwsh` 自己 | ✓ |
| `pwsh` 起的 `cmd.exe`（含重定向） | ✓ |
| `pwsh` 起的任意 C++ 程序 | ✗ |
| 纯 Win32 最小程序（无 WinUI 无 bootstrap） | ✗ |
| `shell.exe` | ✗ |
| **exe 所在目录 / 工作区内** | ✓ |

`winsnip/settings.py` 早就留了 `WINSNIPREC_HOME` 这个口子（原本是给自测用的），
测试时指到工作区即可。

**产品实际运行不受影响** —— 只有这个受限 shell 环境里才需要绕。

---

## 九、其他零散坑

| 坑 | 现象 | 解法 |
|---|---|---|
| `OLDNAMES.lib` 缺失 | `LNK1104` | `/link /NODEFAULTLIB:OLDNAMES`（`lib` 造不出空库） |
| SDK 自带 cppwinrt 头版本冲突 | `C2338 Mismatched C++/WinRT headers` | `INCLUDE` 里**不要**加 `%SDK%\Include\<ver>\cppwinrt` |
| 复制了 ARM64 的 dll | `0xC000007B`（INVALID_IMAGE_FORMAT） | 只用 `runtimes\win-x64\native\`（arm64 按字母序排最前，`$list[0]` 会中招） |
| `UNICODE` 未定义 | `LoadCursorW(nullptr, IDC_CROSS)` 报 `LPSTR → LPCWSTR` | 加 `/DUNICODE /D_UNICODE` |
| `std::min` 被 `windows.h` 的宏吃掉 | `C2589 '(': illegal token on right side of '::'` | 写 `(std::min)(a, b)` |
| WIC 需要 COM | `CoCreateInstance` 静默失败 | 在 `Application::Start` 之前的分支里自己 `CoInitializeEx` |
| 命令行解析 | `swscanf("%s")` 遇到带空格和中文的 exe 路径就废 | 用 `CommandLineToArgvW` |
| `.ps1` 无 BOM | PowerShell 5.1 按 ANSI 读，中文注释让引号错乱 | 存成 **UTF-8 带 BOM** |
| 管道服务单线程 | "先 ping 再 status" 第二次失败（`err=2`） | 一个连接一个线程（见 `tools/recorder_service.py`） |
| Python 写不了 E 盘 | `PermissionError`，但 PowerShell 可以 | 生成到项目目录 → PowerShell 复制过去 |

---

## 十、验证过的稳定性基线

| 场景 | 时长 | 内存 |
|---|---|---|
| 默认页（截图） | 120 秒 | 83.3 → 85.2 → 88.7 → **88.8 MB** |
| 设置页（6 组 28 控件） | 120 秒 | 82.8 → 91.5 → 92.4 → **92.5 MB** |
| 最小模式 level 1~5 | 各 30~40 秒 | 62.9 MB 平直 |

只要内存曲线**趋于平稳**（不是单调上升），就说明没有泄漏型死循环。
反例可参照第三节（63 → 289 MB）。
