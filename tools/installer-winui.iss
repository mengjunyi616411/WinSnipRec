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

[Tasks]
Name: "desktopicon"; Description: "创建桌面快捷方式"; GroupDescription: "附加任务:"; Flags: unchecked
Name: "autostart";   Description: "开机自动启动（登录后静默运行在通知区域）"; GroupDescription: "附加任务:"; Flags: unchecked

[Files]
; 主程序与全部运行时 dll
Source: "{#SourceDir}\shell.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\*.dll";    DestDir: "{app}"; Flags: ignoreversion

; 录制服务（整个 onedir 目录，约 175 MB）
Source: "{#RecorderDir}\*"; DestDir: "{app}\recorder"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#AppShortName}";       Filename: "{app}\{#AppExeName}"
Name: "{group}\卸载 {#AppShortName}";  Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppShortName}"; Filename: "{app}\{#AppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExeName}"; Description: "立即运行 {#AppName}"; Flags: nowait postinstall skipifsilent

[Registry]
; 开机自启：和 Python 版共用同一个值名，只能有一个生效
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; \
    ValueType: string; ValueName: "WinSnipRec"; \
    ValueData: """{app}\{#AppExeName}"" --tray"; \
    Flags: uninsdeletevalue; Tasks: autostart

[UninstallDelete]
; PyInstaller 运行时可能留下的缓存
Type: filesandordirs; Name: "{app}\recorder"
Type: filesandordirs; Name: "{app}"

[Code]
// 安装前检查：shell.exe 必须在源目录里，否则说明没先编译
function InitializeSetup(): Boolean;
begin
  Result := True;
  if not FileExists(ExpandConstant('{#SourceDir}\shell.exe')) then
  begin
    MsgBox('找不到 shell.exe。' + #13#10 +
           '请先运行 winsnip-winui\build.bat shell.cpp 编译主程序。',
           mbError, MB_OK);
    Result := False;
  end;
end;
