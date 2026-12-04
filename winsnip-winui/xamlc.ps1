# xamlc.ps1 —— 不用 MSBuild，直接调 XamlCompiler.exe 编译 XAML
#
# 为什么能这么做：WindowsAppSDK 的 WinUI 包里带了独立的 XamlCompiler.exe
# （tools/net472/，2.4 MB，跑在系统自带的 .NET Framework 4.7.2 上），
# 它的输入输出都是 JSON，不依赖 MSBuild。
#
# JSON 字段格式是从 build/Microsoft.UI.Xaml.Markup.Compiler.interop.targets
# 里的 <CompileXaml> 任务反推出来的。关键几条：
#
#   IsPass1 = true            C++/WinRT 只需 pass1。
#                             pass2 是给"XAML 里引用本项目自己的类型"的场景，
#                             需要 LocalAssembly = 已编译的程序集，纯 XAML 用不到。
#
#   Language = "C++"          'Cpp' / 'CppWinRT' / 'CSharp' / 'CX' 都不认。
#
#   XamlApplications =        @(@{ItemSpec = <App.xaml 的绝对路径>})
#                             用相对路径会报 "值不能为 null。参数名: path1"。
#
#   ReferenceAssemblies =     @(@{ItemSpec = <winmd 绝对路径>}, ...)
#                             必须同时提供两类：
#                               · WindowsAppSDK 的 Microsoft.UI.*.winmd
#                               · SDK 的 References\10.0.x\*\*Contract.winmd
#                             只给 UnionMetadata 的 Windows.winmd 会报
#                             "Type universe cannot resolve assembly:
#                              Windows.Foundation.FoundationContract"。
#
# 用法：
#   .\xamlc.ps1 -ProjectDir .\samples\hello
#   .\xamlc.ps1 -ProjectDir . -AppXaml App.xaml

param(
    [string]$ProjectDir = $PSScriptRoot,
    [string]$AppXaml = "App.xaml",
    [string]$RootNamespace = "WinSnipRec",
    [string]$ProjectName = "WinSnipRec"
)

$ErrorActionPreference = 'Stop'

$project = (Resolve-Path $ProjectDir).Path
$casdk = Join-Path $PSScriptRoot "..\_vsdl18"
$winui = Join-Path $casdk "nuget\microsoft.windowsappsdk.winui.1.8.260803003"
$tools = Join-Path $winui "tools\net472"

# GenXbfPath 要「目录」，XamlCompiler 会自己找 <目录>\<arch>\GenXbf.dll
$genxbfDir = Join-Path $winui "tools"
$compiler = Join-Path $tools "XamlCompiler.exe"
# GenXbfPath 要的是「tools 目录」，不是 GenXbf.dll 本身

if (-not (Test-Path $compiler)) {
    throw "找不到 XamlCompiler.exe: $compiler"
}
$appPath = Join-Path $project $AppXaml
if (-not (Test-Path $appPath)) {
    throw "找不到 $appPath"
}

$gen = Join-Path $project "generated"
if (Test-Path $gen) { Remove-Item $gen -Recurse -Force }
New-Item -ItemType Directory -Force -Path $gen | Out-Null
# XamlIntermediateAssembly 会往这个子目录放东西
New-Item -ItemType Directory -Force -Path (Join-Path $gen "intermediatexaml") | Out-Null
$savedState = Join-Path $gen "XamlSaveStateFile.xml"

# 两类 winmd 都要
$refs = @()
foreach ($dir in @((Join-Path $casdk "winmd"), (Join-Path $casdk "refs"))) {
    if (-not (Test-Path $dir)) { continue }
    foreach ($f in Get-ChildItem $dir -Filter "*.winmd") {
        $refs += @{ ItemSpec = $f.FullName }
    }
}
Write-Host "[xamlc] 引用 winmd: $($refs.Count) 个"

$payload = @{
    Language                = "C++"
    LanguageSourceExtension = ".cpp"
    RootNamespace           = $RootNamespace
    ProjectName             = $ProjectName
    ProjectDirectory        = $project
    ProjectPath             = (Join-Path $project "$ProjectName.vcxproj")
    OutputPath              = $gen
    OutputType              = "AppContainerExe"
    TargetPlatformMinVersion = "10.0.17763.0"
    IsPass1                 = $true
    XamlApplications        = @(@{ ItemSpec = $appPath })
    XamlPages               = @()
    ReferenceAssemblies     = $refs
    ReferenceAssemblyPaths  = @()
    EnableXBindDiagnostics  = $false
    CodeGenerationMode      = "CppWinRT"
    DisableXbfGeneration    = $false
    GenXbfPath              = $genxbfDir
    SavedStateFile          = $savedState
}

$inputJson = Join-Path $gen "input.json"
$outputJson = Join-Path $gen "output.json"
$payload | ConvertTo-Json -Compress -Depth 6 | Set-Content -Encoding UTF8 $inputJson

& $compiler $inputJson $outputJson
$code = $LASTEXITCODE

if (-not (Test-Path $outputJson)) {
    Write-Host "[xamlc] 编译器没有输出 output.json（退出码 $code）"
    exit 1
}

$o = Get-Content $outputJson -Raw -Encoding UTF8 | ConvertFrom-Json
$issues = @($o.MSBuildLogEntries | Where-Object { $_.Type -ge 1 })

Write-Host ""
Write-Host "[xamlc] ---- 结果 ----"
Write-Host ("  退出码         : {0}" -f $code)
Write-Host ("  错误/警告      : {0}" -f $issues.Count)
foreach ($i in ($issues | Select-Object -First 5)) {
    $msg = $i.Message
    if ($msg.Length -gt 120) { $msg = $msg.Substring(0, 120) }
    Write-Host ("    [{0}] {1}" -f $i.ErrorCode, $msg)
}
Write-Host ("  生成代码文件   : {0}" -f $o.GeneratedCodeFiles.Count)
Write-Host ("  生成 xbf       : {0}" -f $o.GeneratedXbfFiles.Count)

$files = @(Get-ChildItem $gen -File -Filter "*.g.*")
if ($files.Count -gt 0) {
    Write-Host ""
    Write-Host "[xamlc] 产物："
    foreach ($f in $files) {
        Write-Host ("  {0,-34} {1,7:N1} KB" -f $f.Name, ($f.Length / 1KB))
    }
}

exit $code
