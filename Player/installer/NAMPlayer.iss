; NAM Player by Umberfield Audio: the Windows installer for the in-house experiment (Inno Setup 6). The program only, no plugin.
[Setup]
AppId={{7D0C4B52-1E9A-4C36-9F0B-52A6E1C7D384}
AppName=NAM Player
AppVersion=0.1.0
AppPublisher=Umberfield Audio
DefaultDirName={autopf}\Umberfield Audio\NAM Player
DisableDirPage=yes
DisableProgramGroupPage=yes
SourceDir=..\..
OutputDir=Player\installer\Output
OutputBaseFilename=NAMPlayer-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
SetupIconFile=installer\Umberfield.ico
WizardSmallImageFile=installer\Umberfield-wizard.bmp,installer\Umberfield-wizard-2x.bmp
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
UninstallDisplayIcon={app}\NAM Player.exe

[Tasks]
Name: "desktopicon"; Description: "Put a NAM Player shortcut on the Desktop"; GroupDescription: "Shortcuts:"

[Files]
Source: "build-player\NAMPlayer_artefacts\Release\Standalone\NAM Player.exe"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Umberfield Audio\NAM Player"; Filename: "{app}\NAM Player.exe"
Name: "{autodesktop}\NAM Player"; Filename: "{app}\NAM Player.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\NAM Player.exe"; Description: "Open NAM Player"; Flags: nowait postinstall skipifsilent
