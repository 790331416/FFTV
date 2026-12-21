[Setup]
AppId={{3AB97A5C-A681-4BF7-92B5-34C1BF90710E}
AppName=FFTV
AppVersion=1.1.1
VersionInfoVersion=1.1.1.0
DefaultDirName={autopf}\FFTV
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\dist
OutputBaseFilename=FFTV-1.1.1-Windows-x64
SetupIconFile=..\favicon_64.ico
UninstallDisplayIcon={app}\FFVideo.exe
DisableProgramGroupPage=yes
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Files]
Source: "..\stage\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{autoprograms}\FFTV"; Filename: "{app}\FFVideo.exe"
Name: "{autodesktop}\FFTV"; Filename: "{app}\FFVideo.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[Run]
Filename: "{app}\FFVideo.exe"; Description: "{cm:LaunchProgram,FFTV}"; Flags: nowait postinstall skipifsilent
