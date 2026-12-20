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
Name: "tuner"; Description: "uFx Tuner (separate VST3 and standalone app)"; Types: full
Name: "commander"; Description: "TheCommander (separate VST3 and standalone app)"; Types: full
Name: "oxyde"; Description: "Oxyde (separate VST3 and standalone app)"; Types: full
Name: "ufeq"; Description: "uFEQ (separate VST3 and standalone app)"; Types: full

[Tasks]
Name: "desktopicon"; Description: "Create desktop shortcuts for the standalone apps"; GroupDescription: "Shortcuts:"

[Files]
Source: "dist\VST3\The Workshop.vst3\*"; DestDir: "{commoncf64}\VST3\The Workshop.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion; Components: vst3
Source: "dist\Scanner\TheWorkshopScanner.exe"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist; Components: vst3
Source: "dist\Scanner\TheWorkshopPackInstaller.exe"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist; Components: vst3
Source: "docs\TheWorkshop-Manual.pdf"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "dist\Standalone\The Workshop.exe"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist; Components: standalone
Source: "dist\Tuner\VST3\uFx Tuner.vst3\*"; DestDir: "{commoncf64}\VST3\uFx Tuner.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion skipifsourcedoesntexist; Components: tuner
Source: "dist\Tuner\Standalone\uFx Tuner.exe"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist; Components: tuner
Source: "dist\TheCommander\VST3\TheCommander.vst3\*"; DestDir: "{commoncf64}\VST3\TheCommander.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion skipifsourcedoesntexist; Components: commander
Source: "dist\TheCommander\Standalone\TheCommander.exe"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist; Components: commander
Source: "dist\Oxyde\VST3\Oxyde.vst3\*"; DestDir: "{commoncf64}\VST3\Oxyde.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion skipifsourcedoesntexist; Components: oxyde
Source: "dist\Oxyde\Standalone\Oxyde.exe"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist; Components: oxyde
Source: "dist\Ufeq\VST3\uFEQ.vst3\*"; DestDir: "{commoncf64}\VST3\uFEQ.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion skipifsourcedoesntexist; Components: ufeq
Source: "dist\Ufeq\Standalone\uFEQ.exe"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist; Components: ufeq

[Icons]
Name: "{autoprograms}\The Workshop"; Filename: "{app}\The Workshop.exe"; Components: standalone
Name: "{autoprograms}\uFx Tuner"; Filename: "{app}\uFx Tuner.exe"; Components: tuner
Name: "{autoprograms}\TheCommander"; Filename: "{app}\TheCommander.exe"; Components: commander
Name: "{autoprograms}\Oxyde"; Filename: "{app}\Oxyde.exe"; Components: oxyde
Name: "{autoprograms}\uFEQ"; Filename: "{app}\uFEQ.exe"; Components: ufeq
Name: "{autoprograms}\The Workshop Manual"; Filename: "{app}\TheWorkshop-Manual.pdf"
Name: "{autodesktop}\The Workshop"; Filename: "{app}\The Workshop.exe"; Components: standalone; Tasks: desktopicon
Name: "{autodesktop}\uFx Tuner"; Filename: "{app}\uFx Tuner.exe"; Components: tuner; Tasks: desktopicon
Name: "{autodesktop}\TheCommander"; Filename: "{app}\TheCommander.exe"; Components: commander; Tasks: desktopicon
Name: "{autodesktop}\Oxyde"; Filename: "{app}\Oxyde.exe"; Components: oxyde; Tasks: desktopicon
Name: "{autodesktop}\uFEQ"; Filename: "{app}\uFEQ.exe"; Components: ufeq; Tasks: desktopicon
Name: "{autodesktop}\The Workshop Manual"; Filename: "{app}\TheWorkshop-Manual.pdf"; Tasks: desktopicon
