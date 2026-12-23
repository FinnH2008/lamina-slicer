[Setup]
AppId={{7B0E3E5C-5B7E-4C0B-9C39-6B1B0F0D51A7}
AppName=Lamina
AppVersion=0.1.0
DefaultDirName={autopf}\Lamina
PrivilegesRequired=lowest
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
SetupIconFile=lamina.ico
UninstallDisplayIcon={app}\Lamina.exe
OutputBaseFilename=Lamina-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "de"; MessagesFile: "compiler:Languages\German.isl"

[Files]
Source: "..\paket\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion

[Icons]
Name: "{autoprograms}\Lamina"; Filename: "{app}\Lamina.exe"
Name: "{autodesktop}\Lamina"; Filename: "{app}\Lamina.exe"

[Run]
Filename: "{app}\Lamina.exe"; Description: "Lamina starten"; Flags: nowait postinstall skipifsilent
