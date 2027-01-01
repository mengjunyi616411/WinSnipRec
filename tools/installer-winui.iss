; WinSnipRec（C++/WinUI 3 版）安装包脚本
;
; 和 Python 版的 tools/installer.iss 是**两个独立产品**：
;   · AppId 不同 —— 可以并存，互不覆盖
;   · 安装目录不同 —— WinSnipRec-WinUI vs WinSnipRec
;   · 注册表自启项**同名**（WinSnipRec）—— 只能有一个生效，
;     后装的那个会覆盖，这个行为是有意的（用户不需要两份都自启）
;
; 用法：
;   ISCC.exe /DAppVersion=1.0.0 /DOutputBase=WinSnipRec-WinUI-Setup-1.0.0 tools\installer-winui.iss
;   或者跑 build_installer_winui.ps1（会自动填版本号）

#define AppName        "WinSnipRec (WinUI 3)"
#define AppShortName   "WinSnipRec WinUI"
#define AppExeName     "shell.exe"
#define AppPublisher   "WinSnipRec contributors"
#define AppUrl         "https://github.com/mengjunyi616411/WinSnipRec"

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif

; C++ 产物：shell.exe + 29 个运行时 dll 都在 winsnip-winui\out
#define SourceDir      "..\winsnip-winui\out"
; 录制服务（PyInstaller onedir 产物）
#define RecorderDir    "..\dist\recorder_svc\WinSnipRecRecorder"

[Setup]
; 故意和 Python 版用不同的 AppId —— 两个实现要能并存
AppId={{C71D8E2A-4F39-4B85-A6D2-9E3C1B7F5A48}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppUrl}
AppSupportURL={#AppUrl}/issues
AppUpdatesURL={#AppUrl}/releases

VersionInfoVersion={#AppVersion}
VersionInfoCompany={#AppPublisher}
VersionInfoDescription={#AppName} 安装程序

DefaultDirName={localappdata}\Programs\WinSnipRec-WinUI
DefaultGroupName={#AppShortName}
DisableProgramGroupPage=yes
DisableDirPage=auto
; 按用户安装，不需要管理员权限
PrivilegesRequired=lowest

; 这台机器上子进程创建 HKCU 卸载键和开始菜单目录会被拒绝访问；
; 安装包本身不写这两处，快捷方式和卸载登记由「安装.bat」在安装完成后补上。
; 卸载仍可运行安装目录里的 unins000.exe。
CreateUninstallRegKey=no

OutputDir=..\dist\installer
#ifndef OutputBase
  #define OutputBase "WinSnipRec-WinUI-Setup-" + AppVersion
#endif
OutputBaseFilename={#OutputBase}
SetupIconFile=..\assets\app.ico
UninstallDisplayIcon={app}\{#AppExeName}
UninstallDisplayName={#AppName}

; 174 MB 的录制服务目录，用 lzma2/fast 平衡体积与时间
Compression=lzma2/fast
SolidCompression=no
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763

[Languages]
Name: "chinese"; MessagesFile: "compiler:Default.isl"

[Files]
; 主程序与全部运行时 dll
Source: "{#SourceDir}\shell.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\*.dll";    DestDir: "{app}"; Flags: ignoreversion
; 界面静态资源（悬停光效噪点贴图等）
Source: "{#SourceDir}\assets\*"; DestDir: "{app}\assets"; Flags: ignoreversion recursesubdirs createallsubdirs

; 录制服务（整个 onedir 目录，约 175 MB）
Source: "{#RecorderDir}\*"; DestDir: "{app}\recorder"; Flags: ignoreversion recursesubdirs createallsubdirs

[Run]
Filename: "{app}\{#AppExeName}"; Description: "立即运行 {#AppName}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; PyInstaller 运行时可能留下的缓存
Type: filesandordirs; Name: "{app}\recorder"
Type: filesandordirs; Name: "{app}"
