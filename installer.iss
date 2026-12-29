#define MyAppName "StarContext"
#define MyAppPublisher "ShternWare"
#define MyAppURL "https://github.com/testednation/StarContext"
#define MyAppExeName "StarContext.exe"
#ifndef MyAppVersion
  #define MyAppVersion "0.1.0"
#endif

[Setup]
AppId={{9C2E7B10-4D3A-4E81-A8C5-6F31B90E11A2}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
AllowNoIcons=yes
OutputDir=dist
OutputBaseFilename=StarContext-{#MyAppVersion}-Setup
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequiredOverridesAllowed=dialog

[Tasks]
Name: "desktopicon"; Description: "Create a &Desktop shortcut for StarContext Studio"; GroupDescription: "Shortcuts:"
Name: "autostart"; Description: "Start StarContext Local Shell & Explorer Daemon at logon"; GroupDescription: "Integration:"
Name: "win11unified"; Description: "Enable Windows 11 Unified Single-Tier Menu (removes 'Show more options')"; GroupDescription: "Integration:"

[Files]
Source: "bin\StarContext.exe"; DestDir: "{app}"; Check: Is64BitInstallMode; Flags: ignoreversion
Source: "bin\StarContextHook64.dll"; DestDir: "{app}"; Check: Is64BitInstallMode; Flags: ignoreversion
Source: "bin\StarContext-x86.exe"; DestDir: "{app}"; DestName: "StarContext.exe"; Check: not Is64BitInstallMode; Flags: ignoreversion
Source: "bin\StarContextHook32.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "src\sdk\starcontext_api.h"; DestDir: "{app}\sdk"; Flags: ignoreversion
Source: "README.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\StarContext Studio"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Start Local Shell Daemon"; Filename: "{app}\{#MyAppExeName}"; Parameters: "--daemon"
Name: "{autodesktop}\StarContext Studio"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "StarContextDaemon"; ValueData: """{app}\{#MyAppExeName}"" --daemon"; Flags: uninsdeletevalue; Tasks: autostart
Root: HKCU; Subkey: "Software\Classes\CLSID\{{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}\InprocServer32"; ValueType: string; ValueName: ""; ValueData: ""; Flags: uninsdeletekey; Tasks: win11unified

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Launch StarContext Studio"; Flags: nowait postinstall skipifsilent
