# build_installer_winui.ps1 —— 打包 C++/WinUI 3 版的安装包
#
# 三步：
#   1. 编译 shell.exe（调 winsnip-winui\build.bat）
#   2. 用 PyInstaller 把 tools/recorder_service.py 打成 onedir 的
#      WinSnipRecRecorder.exe —— 这样安装包不依赖用户装 Python
#   3. 调 Inno Setup 出安装包
#
# 用法：
#   .\build_installer_winui.ps1                 # 全量
#   .\build_installer_winui.ps1 -SkipApp        # 跳过第 1 步
#   .\build_installer_winui.ps1 -SkipRecorder   # 跳过第 2 步（已经有产物时）
#   .\build_installer_winui.ps1 -SkipInstaller  # 只编译，不打包
#
# 为什么用 --onedir 而不是 --onefile：
#   onefile 每次启动都要把自身解压到 %TEMP%，启动慢 2-3 秒，
#   而且在 %TEMP% 不可写的环境里直接起不来（本机实测踩过）。
#   onedir 体积大一点但启动快、无临时目录依赖。

param(
    [switch]$SkipApp,
    [switch]$SkipRecorder,
    [switch]$SkipInstaller
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
if (-not (Test-Path (Join-Path $root 'winsnip-winui'))) {
    # 脚本在 tools\ 下
    $root = Split-Path $PSScriptRoot -Parent
}

$vpy = Join-Path (Split-Path $root -Parent) '.venv\Scripts\python.exe'
if (-not (Test-Path $vpy)) {
    $vpy = 'python'
}

Write-Host "=== WinSnipRec (WinUI 3) 打包 ===" -ForegroundColor Cyan
Write-Host "项目根: $root"

# ---------------------------------------------------------------------------
# 版本号：从 winsnip/__init__.py 读，和 Python 版共用
# ---------------------------------------------------------------------------
$version = '1.0.0'
$initPy = Join-Path $root 'winsnip\__init__.py'
if (Test-Path $initPy) {
    $m = Select-String -Path $initPy -Pattern '__version__\s*=\s*"([^"]+)"'
    if ($m) { $version = $m.Matches[0].Groups[1].Value }
}
$numeric = ($version -split '-')[0]
Write-Host "版本: $version（安装包版本号用 $numeric）"

# ---------------------------------------------------------------------------
# 1. 编译主程序
# ---------------------------------------------------------------------------
if (-not $SkipApp) {
    Write-Host ""
    Write-Host "--- 1/3 编译 shell.exe ---" -ForegroundColor Yellow
    Push-Location (Join-Path $root 'winsnip-winui')
    try {
        & cmd /c "build.bat shell.cpp 2>&1" | Select-String -Pattern 'error|OK ->' |
            ForEach-Object { "  $($_.Line.Trim())" }
        if ($LASTEXITCODE -ne 0) { throw "build.bat 失败（退出码 $LASTEXITCODE）" }
    } finally {
        Pop-Location
    }
} else {
    Write-Host "--- 1/3 跳过编译 ---" -ForegroundColor DarkGray
}

$exe = Join-Path $root 'winsnip-winui\out\shell.exe'
if (-not (Test-Path $exe)) {
    throw "找不到 $exe，先跑一次不跳过编译的构建"
}
Write-Host ("  shell.exe  {0:N0} KB" -f ((Get-Item $exe).Length / 1KB))

# ---------------------------------------------------------------------------
# 2. 打包录制服务
# ---------------------------------------------------------------------------
$recorderDist = Join-Path $root 'dist\recorder_svc\WinSnipRecRecorder'
$recorderExe = Join-Path $recorderDist 'WinSnipRecRecorder.exe'
if (-not $SkipRecorder) {
    Write-Host ""
    Write-Host "--- 2/3 打包录制服务 ---" -ForegroundColor Yellow
    $work = Join-Path $root 'build\recorder_svc'
    Remove-Item $work, (Join-Path $root 'dist\recorder_svc') -Recurse -Force -ErrorAction SilentlyContinue

    $args = @(
        '-m', 'PyInstaller', '--onedir', '--noconsole',
        '--name', 'WinSnipRecRecorder',
        '--distpath', (Join-Path $root 'dist\recorder_svc'),
        '--workpath', $work,
        '--specpath', $work,
        '--hidden-import', 'winsnip.core.recorder',
        '--hidden-import', 'winsnip.core.encoder',
        '--hidden-import', 'winsnip.core.screen',
        '--hidden-import', 'winsnip.core.audio',
        '--hidden-import', 'PySide6.QtCore',
        (Join-Path $root 'tools\recorder_service.py')
    )
    & $vpy @args 2>&1 | Select-Object -Last 3 | ForEach-Object { "  $_" }
    if ($LASTEXITCODE -ne 0) { throw "PyInstaller 失败（退出码 $LASTEXITCODE）" }
} else {
    Write-Host "--- 2/3 跳过录制服务 ---" -ForegroundColor DarkGray
}

if (-not (Test-Path $recorderExe)) {
    throw "找不到 $recorderExe"
}
$recSize = (Get-ChildItem $recorderDist -Recurse -File | Measure-Object Length -Sum).Sum
$recCount = (Get-ChildItem $recorderDist -Recurse -File).Count
Write-Host ("  WinSnipRecRecorder  {0:N1} MB / {1} 个文件" -f ($recSize / 1MB), $recCount)

# ---------------------------------------------------------------------------
# 3. 打安装包
# ---------------------------------------------------------------------------
if (-not $SkipInstaller) {
    Write-Host ""
    Write-Host "--- 3/3 打安装包 ---" -ForegroundColor Yellow

    # Inno Setup 默认按用户安装到 %LOCALAPPDATA%\Programs，不是 Program Files
    $iscc = @(
        (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
        'C:\Program Files (x86)\Inno Setup 6\ISCC.exe',
        'C:\Program Files\Inno Setup 6\ISCC.exe'
    ) | Where-Object { Test-Path $_ } | Select-Object -First 1

    if (-not $iscc) {
        throw "找不到 ISCC.exe（Inno Setup 6 没装）"
    }
    Write-Host "  ISCC: $iscc"

    $iss = Join-Path $root 'tools\installer-winui.iss'
    & $iscc "/DAppVersion=$numeric" "/DOutputBase=WinSnipRec-WinUI-Setup-$version" $iss 2>&1 |
        Select-String -Pattern 'Successful|Error|Compiling|Output' |
        ForEach-Object { "  $($_.Line.Trim())" }
    if ($LASTEXITCODE -ne 0) { throw "ISCC 失败（退出码 $LASTEXITCODE）" }

    $setup = Get-ChildItem (Join-Path $root 'dist\installer') -Filter "WinSnipRec-WinUI-Setup-$version.exe" -ErrorAction SilentlyContinue
    if ($setup) {
        Write-Host ""
        Write-Host ("=== 完成：{0}  {1:N1} MB ===" -f $setup.Name, ($setup.Length / 1MB)) -ForegroundColor Green
        Write-Host "    $($setup.FullName)"
    }
} else {
    Write-Host "--- 3/3 跳过安装包 ---" -ForegroundColor DarkGray
}
