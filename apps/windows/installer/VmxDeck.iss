; VMX Deck for Windows: the Inno Setup installer. tools/release/package.py
; compiles it with the published app (with the Visual C++ runtime added) and
; the version:
;
;   ISCC.exe /DAppVersion=0.1.0 /DSourceDir=<app folder> /DOutputDir=<dist> VmxDeck.iss
;
; It installs for the current user (no administrator rights), under
; %LOCALAPPDATA%\Programs\VMX Deck, with a Start menu shortcut. The app's own
; "Launch at login" setting writes the per-user Run value; uninstalling
; removes it.

#ifndef AppVersion
  #error Pass /DAppVersion=<version>
#endif
#ifndef SourceDir
  #error Pass /DSourceDir=<published app folder>
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif

[Setup]
; Never change AppId: Windows matches upgrades and the uninstaller by it.
AppId={{61B52146-8723-4D1B-A7A0-60171DD27116}
AppName=VMX Deck
AppVersion={#AppVersion}
AppVerName=VMX Deck {#AppVersion}
AppPublisher=Kyle O'Shaughnessy
AppPublisherURL=https://github.com/kohsh/vmx-deck
AppSupportURL=https://github.com/kohsh/vmx-deck/issues
AppUpdatesURL=https://github.com/kohsh/vmx-deck/releases
VersionInfoVersion={#AppVersion}
DefaultDirName={autopf}\VMX Deck
DefaultGroupName=VMX Deck
DisableProgramGroupPage=yes
DisableDirPage=auto
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; Windows 10 2004, the app's minimum (TargetPlatformMinVersion).
MinVersion=10.0.19041
LicenseFile={#SourceDir}\LICENSE
SetupIconFile=..\VmxDeckMixer\Assets\AppIcon.ico
UninstallDisplayIcon={app}\VmxDeckMixer.exe
UninstallDisplayName=VMX Deck
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
; Close a running copy before replacing its files, and start it again after.
CloseApplications=force
RestartApplications=yes
OutputDir={#OutputDir}
OutputBaseFilename=VMX-Deck-{#AppVersion}-windows-x64-setup

[Files]
; Includes bundled firmware\*.embr packages (recursesubdirs).
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\VMX Deck"; Filename: "{app}\VmxDeckMixer.exe"

[Run]
Filename: "{app}\VmxDeckMixer.exe"; Description: "Start VMX Deck"; Flags: nowait postinstall skipifsilent

[UninstallRun]
; Stop the tray app so its files can be removed.
Filename: "{sys}\taskkill.exe"; Parameters: "/F /IM VmxDeckMixer.exe"; Flags: runhidden; RunOnceId: "StopVmxDeck"

[Registry]
; The app's "Launch at login" value (VmxDeckKit/LaunchAtLogin.cs).
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueName: "VMX Deck"; Flags: uninsdeletevalue dontcreatekey
