#define MyAppName "StarContext"
#define MyAppPublisher "ShternWare"
#define MyAppURL "https://github.com/testednation/StarContext"
#define MyAppExeName "StarContext.exe"
#ifndef MyAppVersion
  #define MyAppVersion "0.2.0"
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
MinVersion=5.01sp3

[Tasks]
Name: "desktopicon"; Description: "Create a &Desktop shortcut for StarContext Studio"; GroupDescription: "Shortcuts:"
Name: "autostart"; Description: "Start StarContext Local Shell & Explorer Daemon at logon"; GroupDescription: "Integration:"
Name: "autocopy"; Description: "Enable Auto-Copy File Path on Highlight (with Smart Clipboard Guard)"; GroupDescription: "UX Tweaks:"; Flags: unchecked
Name: "win11unified"; Description: "Enable Windows 11 Unified Single-Tier Menu (removes 'Show more options')"; GroupDescription: "Integration:"; MinVersion: 10.0.22000

[Files]
; 64-bit Windows (Vista - Win11 x64): install native x64 + 32-bit WoW64 bridge worker & hook DLL
Source: "bin\StarContext.exe"; DestDir: "{app}"; Check: Is64BitInstallMode; Flags: ignoreversion
Source: "bin\StarContextHook64.dll"; DestDir: "{app}"; Check: Is64BitInstallMode; Flags: ignoreversion
Source: "bin\StarContext-x86.exe"; DestDir: "{app}"; Check: Is64BitInstallMode; Flags: ignoreversion
Source: "bin\StarContextHook32.dll"; DestDir: "{app}"; Check: Is64BitInstallMode; Flags: ignoreversion

; 32-bit Windows (Vista - Win11 x86)
Source: "bin\StarContext-x86.exe"; DestDir: "{app}"; DestName: "StarContext.exe"; Check: not Is64BitInstallMode; MinVersion: 6.0; Flags: ignoreversion
Source: "bin\StarContextHook32.dll"; DestDir: "{app}"; Check: not Is64BitInstallMode; MinVersion: 6.0; Flags: ignoreversion

; Windows XP SP3 / Server 2003 (32-bit, Subsystem 5.01, zero Vista+ imports)
Source: "bin\StarContext-xp.exe"; DestDir: "{app}"; DestName: "StarContext.exe"; OnlyBelowVersion: 6.0; Flags: ignoreversion
Source: "bin\StarContextHookXP.dll"; DestDir: "{app}"; OnlyBelowVersion: 6.0; Flags: ignoreversion

; Local Shell C SDK & Docs
Source: "src\sdk\starcontext_api.h"; DestDir: "{app}\sdk"; Flags: ignoreversion
Source: "README.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\StarContext Studio"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Start Local Shell Daemon"; Filename: "{app}\{#MyAppExeName}"; Parameters: "--daemon"
Name: "{autodesktop}\StarContext Studio"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "StarContextDaemon"; ValueData: """{app}\{#MyAppExeName}"" --daemon"; Flags: uninsdeletevalue; Tasks: autostart and not autocopy
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "StarContextDaemon"; ValueData: """{app}\{#MyAppExeName}"" --daemon --auto-copy on"; Flags: uninsdeletevalue; Tasks: autostart and autocopy
Root: HKCU; Subkey: "Software\Classes\CLSID\{{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}\InprocServer32"; ValueType: string; ValueName: ""; ValueData: ""; Flags: uninsdeletekey; Tasks: win11unified

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Launch StarContext Studio"; Flags: nowait postinstall skipifsilent
