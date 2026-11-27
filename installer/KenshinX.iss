; Instalador de Kenshin X para Windows (Inno Setup 6)
; Uso: compila el proyecto en Release y luego ejecuta:  iscc installer\KenshinX.iss
; El instalador queda en build\installer\

#define AppName "Kenshin X"
#define AppVersion "0.4.0"
#define Publisher "Puro Sampling"
#define BuildDir "..\build\KenshinX_artefacts\Release"

[Setup]
AppId={{7B3E2A64-5C1D-4F8E-9A27-D1E0B6C94F35}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#Publisher}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
OutputDir=..\build\installer
OutputBaseFilename=KenshinX-Setup-{#AppVersion}
SetupIconFile=..\Assets\icon.ico
UninstallDisplayIcon={app}\Kenshin X.exe
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
PrivilegesRequired=admin
WizardStyle=modern

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"

[Types]
Name: "full"; Description: "Instalacion completa"
Name: "custom"; Description: "Personalizada"; Flags: iscustom

[Components]
Name: "vst3"; Description: "Plugin VST3 (FL Studio, Ableton, Reaper, etc.)"; Types: full
Name: "standalone"; Description: "Version Standalone (programa independiente)"; Types: full

[Tasks]
Name: "desktopicon"; Description: "Crear un icono en el escritorio"; Components: standalone; Flags: unchecked

[Files]
Source: "{#BuildDir}\VST3\Kenshin X.vst3\*"; DestDir: "{commoncf64}\VST3\Kenshin X.vst3"; Components: vst3; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#BuildDir}\Standalone\Kenshin X.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion

[Icons]
Name: "{group}\Kenshin X"; Filename: "{app}\Kenshin X.exe"; Components: standalone
Name: "{autodesktop}\Kenshin X"; Filename: "{app}\Kenshin X.exe"; Tasks: desktopicon; Components: standalone

[Run]
Filename: "{app}\Kenshin X.exe"; Description: "Abrir Kenshin X"; Components: standalone; Flags: nowait postinstall skipifsilent unchecked
