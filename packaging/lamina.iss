#define Version GetVersionNumbersString("..\paket\Lamina.exe")

[Setup]
AppId={{7B0E3E5C-5B7E-4C0B-9C39-6B1B0F0D51A7}
AppName=Lamina
AppVersion={#Version}
; Laeuft Lamina noch einmal offen, wartet das Update bis zum naechsten Beenden.
AppMutex=Lamina-laeuft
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

[UninstallDelete]
Type: filesandordirs; Name: "{localappdata}\Lamina\Lamina\ki"

[Run]
Filename: "{app}\Lamina.exe"; Description: "Lamina starten"; Flags: nowait postinstall skipifsilent
Filename: "{app}\Lamina.exe"; Flags: nowait; Check: RestartWanted

[Code]
function RestartWanted: Boolean;
begin
  Result := ExpandConstant('{param:restart|0}') = '1';
end;
