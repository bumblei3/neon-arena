; NeonArena Prototype — Windows Installer (Phase 5b-ii)
; Build with Inno Setup:  iscc /DMyAppVersion=0.70 neon-arena-prototype.iss
;
; Expected layout: the CI windows artifact (neon-arena.exe, the tools
; exes and all runtime DLLs, flat) staged under SourceDir, which
; defaults to ..\dist-win-source next to this script's parent folder
; (prototypes/sdl2-gl3). CI passes /DSourceDir=<abs path> explicitly.

#ifndef MyAppVersion
#define MyAppVersion "0.70"
#endif

#ifndef SourceDir
#define SourceDir "..\dist-win-source"
#endif

[Setup]
AppId={{A7E5C2D1-9B4F-4E8A-B3C6-5D2F1A8E7B4D}
AppName=NeonArena Prototype
AppVersion={#MyAppVersion}
AppPublisher=bumblei3
AppPublisherURL=https://github.com/bumblei3/neon-arena
AppSupportURL=https://github.com/bumblei3/neon-arena/issues
AppUpdatesURL=https://github.com/bumblei3/neon-arena/releases
DefaultDirName={autopf}\NeonArenaPrototype
DefaultGroupName=NeonArena Prototype
AllowNoIcons=yes
OutputDir=..\dist
OutputBaseFilename=neonarena-prototype-{#MyAppVersion}-windows-setup
Compression=lzma
SolidCompression=yes
WizardStyle=modern
SetupIconFile=..\assets\neon-arena-prototype.ico
UninstallDisplayIcon={app}\neon-arena.exe
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "german"; MessagesFile: "compiler:Languages\German.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; Game + tools + runtime DLLs (flat artifact layout)
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

; Documentation
Source: "..\README-quickstart.md"; DestDir: "{app}"; Flags: ignoreversion; DestName: "README.txt"

[Icons]
Name: "{group}\NeonArena Prototype"; Filename: "{app}\neon-arena.exe"; WorkingDir: "{app}"; IconFilename: "{app}\neon-arena.exe"
Name: "{group}\{cm:UninstallProgram,NeonArena Prototype}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\NeonArena Prototype"; Filename: "{app}\neon-arena.exe"; WorkingDir: "{app}"; IconFilename: "{app}\neon-arena.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\neon-arena.exe"; Description: "{cm:LaunchProgram,NeonArena Prototype}"; Flags: nowait postinstall skipifsilent
