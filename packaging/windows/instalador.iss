; Instalador de Tabú para Windows. Lo arma .github/workflows/windows.yml con Inno Setup 6.
#ifndef Version
  #define Version "0.0.0"
#endif
#ifndef Origen
  #define Origen "..\..\paquete"
#endif
[Setup]
AppId={{6E0B4F0E-7C1B-4E0B-9B53-7A2D5B8F41C6}
AppName=Tabú
AppVersion={#Version}
AppVerName=Tabú {#Version}
AppPublisher=swag-cl
AppPublisherURL=https://github.com/swag-cl/tabu
AppSupportURL=https://github.com/swag-cl/tabu/issues
DefaultDirName={autopf}\Tabu
DefaultGroupName=Tabú
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
LicenseFile={#Origen}\licencias\GPL-3.0.txt
OutputBaseFilename=Tabu-{#Version}-Windows
SetupIconFile=app.ico
UninstallDisplayIcon={app}\tabu.exe
Compression=lzma2/max
SolidCompression=yes
LZMANumBlockThreads=4
WizardStyle=modern
ChangesAssociations=yes
CloseApplications=yes
[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"
[CustomMessages]
es.Asociar=Abrir con Tabú los archivos de Guitar Pro (.gp, .gpx, .gp5, .gp4 y .gp3)
en.Asociar=Open Guitar Pro files (.gp, .gpx, .gp5, .gp4, .gp3) with Tabú
[Tasks]
Name: "asociar"; Description: "{cm:Asociar}"
Name: "escritorio"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked
[Files]
Source: "{#Origen}\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
[Icons]
Name: "{autoprograms}\Tabú"; Filename: "{app}\tabu.exe"
Name: "{autodesktop}\Tabú"; Filename: "{app}\tabu.exe"; Tasks: escritorio
[Registry]
Root: HKA; Subkey: "Software\Classes\Tabu.Tablatura"; ValueType: string; ValueData: "Tablatura de Guitar Pro"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\Tabu.Tablatura\DefaultIcon"; ValueType: string; ValueData: "{app}\tabu.exe,0"
Root: HKA; Subkey: "Software\Classes\Tabu.Tablatura\shell\open\command"; ValueType: string; ValueData: """{app}\tabu.exe"" ""%1"""
#sub Extension
  #define E Ext[I]
Root: HKA; Subkey: "Software\Classes\{#E}\OpenWithProgids"; ValueType: string; ValueName: "Tabu.Tablatura"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\{#E}"; ValueType: string; ValueData: "Tabu.Tablatura"; Tasks: asociar; Flags: uninsdeletevalue createvalueifdoesntexist
#endsub
#dim Ext[5] {".gp", ".gpx", ".gp5", ".gp4", ".gp3"}
#define I
#for {I = 0; I < 5; I++} Extension
[Run]
Filename: "{app}\tabu.exe"; Description: "{cm:LaunchProgram,Tabú}"; Flags: nowait postinstall skipifsilent
