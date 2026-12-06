; AirPods Control 설치 프로그램 (Inno Setup 6)
;   먼저 build.ps1 로 빌드한 뒤:  ./build.ps1 -Installer
;   결과: build\installer\AirPodsControl-Setup.exe
; 관리자 권한 없이 현재 사용자에게만 설치한다(%LocalAppData%\Programs\AirPods Control).
; MagicAAP 드라이버는 들어 있지 않다. 노이즈 제어 등 기기 설정에는 따로 설치해야 한다.

#define AppName "AirPods Control"
#define AppVersion "1.2.0"
#define AppExe "AirPodsControl.exe"

[Setup]
AppId={{6B0C2B5E-4F1D-4E0A-9C57-2A8D3E61F7B4}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.19041
OutputDir=build\installer
OutputBaseFilename=AirPodsControl-Setup
SetupIconFile=src\app.ico
UninstallDisplayIcon={app}\{#AppExe}
UninstallDisplayName={#AppName}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
; 앱이 켜져 있으면 설치·제거 전에 끄도록 안내한다(앱이 만드는 뮤텍스 이름).
AppMutex=AirPodsControl.SingleInstance

[Languages]
#if FileExists(AddBackslash(CompilerPath) + "Languages\Korean.isl")
Name: "korean"; MessagesFile: "compiler:Languages\Korean.isl"
#endif
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "autostart"; Description: "Windows 시작 시 자동 실행 / Start with Windows"

[Files]
; 런타임이 함께 들어 있는 빌드 폴더 전체. 디버그용 파일은 뺀다.
Source: "build\Release\*"; DestDir: "{app}"; Excludes: "*.pdb,*.ipdb,*.iobj,*.ilk,*.exp,*.lib"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Registry]
; 앱 안의 "윈도우 시작 시 자동 실행" 설정과 같은 값이다. 제거할 때는 어느 쪽에서 켰든 지운다.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "AirPodsControl"; ValueData: """{app}\{#AppExe}"""; Tasks: autostart
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueName: "AirPodsControl"; Flags: dontcreatekey uninsdeletevalue

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent
