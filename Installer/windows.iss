; Windows-Installer für FL Video Sync (Inno Setup 6)
; Bauen: iscc /DAppVersion=1.0.0 Installer\windows.iss

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif

#define AppName "FL Video Sync"
#define PluginDir "..\build\FLVideoSync_artefacts\Release\VST3\FL Video Sync.vst3"

[Setup]
AppId={{6C1E2B7A-4F0D-4E8B-9A57-3D2F1C9B8E41}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=pocketdigits
AppPublisherURL=https://pocketdigits.github.io
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
DirExistsWarning=no
UninstallDisplayName={#AppName}
UninstallFilesDir={commonappdata}\{#AppName}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
MinVersion=10.0
OutputDir=..\build\installer
OutputBaseFilename=FL-Video-Sync-{#AppVersion}-Windows-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes

[Languages]
Name: "de"; MessagesFile: "compiler:Languages\German.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[Messages]
de.FinishedLabel=FL Video Sync wurde installiert.%n%nIn FL Studio: Options → Manage plugins → Find plugins. Danach das Plugin in einen freien Mixer-Insert laden.
en.FinishedLabel=FL Video Sync has been installed.%n%nIn FL Studio: Options → Manage plugins → Find plugins, then load the plugin on a free mixer insert.

[InstallDelete]
; Alte Version vollständig ersetzen
Type: filesandordirs; Name: "{commoncf64}\VST3\FL Video Sync.vst3"

[Files]
Source: "{#PluginDir}\*"; DestDir: "{commoncf64}\VST3\FL Video Sync.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\FL Video Sync.vst3"
