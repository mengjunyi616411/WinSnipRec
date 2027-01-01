@echo off
rem ---------------------------------------------------------------------------
rem WinSnipRec —— C++/WinRT + WinUI 3 的构建脚本
rem
rem 这套工具链不是用 VS Installer 装的（那台机器上引导器卡在认证环节），
rem 而是从微软的 catalog 直接取包拼出来的：
rem
rem   MSVC 14.44.35207   ← 解压 VS Build Tools 的 vsix
rem   Windows SDK 10.0.26100 ← msiexec /a 解包 26 个 msi
rem   C++/WinRT 投影     ← cppwinrt.exe 从 28 个 winmd 生成
rem   WindowsAppSDK 2.7  ← NuGet 包
rem
rem 目录约定（都在这台机器的 E 盘 / 项目 _vsdl 下）：
rem   E:\VS2022\BuildTools\VC\Tools\MSVC\14.44.35207
rem   E:\WindowsKits\10\Windows Kits\10
rem   <项目>\_vsdl\winrt          （生成的 C++/WinRT 头）
rem   <项目>\_vsdl\nuget\...      （WindowsAppSDK 各包）
rem ---------------------------------------------------------------------------

setlocal

set PROJECT=%~dp0..
set MSVC=E:\VS2022\BuildTools\VC\Tools\MSVC\14.44.35207
set KITS=E:\WindowsKits\10\Windows Kits\10
set SDKV=10.0.26100.0
set CASDK=%PROJECT%\_vsdl18
set OUT=%~dp0out

if not exist "%OUT%" mkdir "%OUT%"

rem ---- 编译器与工具 ----
set PATH=%MSVC%\bin\Hostx86\x64;%KITS%\bin\%SDKV%\x64;%PATH%

rem ---- 头文件 ----
rem 注意：不要加 %KITS%\Include\%SDKV%\cppwinrt ——
rem SDK 自带的那份 base.h 版本和 cppwinrt 3.1 生成的不一致，
rem 会报 "Mismatched C++/WinRT headers"。只用 %CASDK% 下自己生成的。
set _INC=%MSVC%\include
set _INC=%_INC%;%KITS%\Include\%SDKV%\ucrt
set _INC=%_INC%;%KITS%\Include\%SDKV%\um
set _INC=%_INC%;%KITS%\Include\%SDKV%\shared
set _INC=%_INC%;%KITS%\Include\%SDKV%\winrt
set _INC=%_INC%;%CASDK%
set _INC=%_INC%;%CASDK%\nuget\microsoft.windowsappsdk.foundation.1.8.260803002\include
set _INC=%_INC%;%CASDK%\nuget\microsoft.windowsappsdk.interactiveexperiences.1.8.260708001\include
set _INC=%_INC%;%CASDK%\nuget\microsoft.windowsappsdk.winui.1.8.260803003\include
set INCLUDE=%_INC%

rem ---- 库 ----
set _LIBDATA=%MSVC%\lib\x64
set _LIBDATA=%_LIBDATA%;%KITS%\Lib\%SDKV%\ucrt\x64
set _LIBDATA=%_LIBDATA%;%KITS%\Lib\%SDKV%\um\x64
set _LIBDATA=%_LIBDATA%;%CASDK%\nuget\microsoft.windowsappsdk.foundation.1.8.260803002\lib\native\x64
set _LIBDATA=%_LIBDATA%;%CASDK%\nuget\microsoft.windowsappsdk.interactiveexperiences.1.8.260708001\lib\native\x64
set LIB=%_LIBDATA%

echo [build] compiler:
cl 2>&1 | findstr /C:"Version"
echo.

set SRC=app.cpp
if not "%~1"=="" set SRC=%~1

echo [build] %SRC%
rem /NODEFAULTLIB:OLDNAMES —— MSVC 的 lib\x64 里没有这个兼容占位库，
rem 不排除的话链接器会报 LNK1104。
set OUTNAME=%~n1
if "%OUTNAME%"=="" set OUTNAME=app

rem /Zi /DEBUG /MAP 产出 pdb + map：
rem   · pdb 让崩溃 dump 能解析出函数名
rem   · map 让「事件日志里的错误偏移」可以直接对到函数名，不用 WinDbg
rem /DUNICODE /D_UNICODE：Win32 API 走宽字符版本（LoadCursorW 之类）
cl /nologo /std:c++17 /EHsc /W4 /permissive- /utf-8 /Zi /DEBUG /MAP ^
   /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0A00 ^
   "%SRC%" /Fo:"%OUT%\%OUTNAME%.obj" /Fd:"%OUT%\%OUTNAME%.pdb" ^
   /Fe:"%OUT%\%OUTNAME%.exe" ^
   /link /MAP:"%OUT%\%OUTNAME%.map" /NODEFAULTLIB:OLDNAMES ^
   Microsoft.WindowsAppRuntime.Bootstrap.lib WindowsApp.lib ^
   Shell32.lib Ole32.lib User32.lib Advapi32.lib ^
   Gdi32.lib Gdiplus.lib Windowscodecs.lib Winhttp.lib Shlwapi.lib Comdlg32.lib

if errorlevel 1 (
    echo.
    echo [build] FAILED
    exit /b 1
)

rem ---- 把运行时 dll 铺到 exe 旁边（只取 x64，逐个目录显式 copy，不用 xcopy） ----
echo.
echo [build] copying x64 runtime dlls

set D1=%CASDK%\nuget\microsoft.windowsappsdk.winui.1.8.260803003\runtimes-framework\win-x64\native
set D2=%CASDK%\nuget\microsoft.windowsappsdk.foundation.1.8.260803002\runtimes-framework\win-x64\native
set D3=%CASDK%\nuget\microsoft.windowsappsdk.interactiveexperiences.1.8.260708001\runtimes-framework\win-x64\native
set D4=%CASDK%\nuget\microsoft.windowsappsdk.foundation.1.8.260803002\runtimes\win-x64\native

for %%D in ("%D1%" "%D2%" "%D3%" "%D4%") do (
    if exist "%%~D" (
        copy /Y "%%~D\*.dll" "%OUT%\" >nul 2>&1
        echo   %%~nxD ... done
    )
)

set COPIED=0
for %%F in ("%OUT%\*.dll") do set /a COPIED+=1
echo   total dll: %COPIED%

rem ---- 界面用到的静态资源（悬停光效噪点贴图等） ----
if exist "%~dp0assets" (
    if not exist "%OUT%\assets" mkdir "%OUT%\assets"
    copy /Y "%~dp0assets\*" "%OUT%\assets\" >nul 2>&1
    echo   assets ... done
)

echo.
echo [build] OK  -> %OUT%\%OUTNAME%.exe
echo [build] run: "%OUT%\%OUTNAME%.exe"

endlocal
