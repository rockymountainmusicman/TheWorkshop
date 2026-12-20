; Inno Setup script, built by the CI workflow (see .github/workflows/build.yml)
[Setup]
AppId={{3B9F2C61-84D7-4E0A-B1C5-6A27D0E8F4B9}
AppName=The Workshop
AppVersion=0.1.0
AppPublisher=uFx
DefaultDirName={autopf}\The Workshop
DisableProgramGroupPage=yes
SourceDir=..
OutputDir=installer\Output
OutputBaseFilename=TheWorkshop-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
PrivilegesRequired=admin

[Types]
Name: "full"; Description: "Full installation"
Name: "custom"; Description: "Custom installation"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plugin"; Types: full custom; Flags: fixed
Name: "standalone"; Description: "Standalone application"; Types: full

[Tasks]
Name: "desktopicon"; Description: "Create desktop shortcuts for the standalone apps"; GroupDescription: "Shortcuts:"

[Files]
Source: "dist\VST3\The Workshop.vst3\*"; DestDir: "{commoncf64}\VST3\The Workshop.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion; Components: vst3
Source: "dist\Scanner\TheWorkshopScanner.exe"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist; Components: vst3
Source: "dist\Scanner\TheWorkshopPackInstaller.exe"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist; Components: vst3
Source: "docs\TheWorkshop-Manual.pdf"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "dist\Standalone\The Workshop.exe"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist; Components: standalone

[Icons]
Name: "{autoprograms}\The Workshop"; Filename: "{app}\The Workshop.exe"; Components: standalone
Name: "{autoprograms}\The Workshop Manual"; Filename: "{app}\TheWorkshop-Manual.pdf"
Name: "{autodesktop}\The Workshop"; Filename: "{app}\The Workshop.exe"; Components: standalone; Tasks: desktopicon
Name: "{autodesktop}\The Workshop Manual"; Filename: "{app}\TheWorkshop-Manual.pdf"; Tasks: desktopicon
