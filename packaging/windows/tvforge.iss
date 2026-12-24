; TVForge installer (Inno Setup 6.3 or later), made by build_windows.bat:
;   ISCC /DMyAppVersion=1.5.0 /DSourceDir=<dist\TVForge> tvforge.iss

#ifndef MyAppVersion
  #define MyAppVersion "1.5.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\dist\TVForge"
#endif

[Setup]
AppId={{8B7D3C1E-5F2A-4E6B-9C1D-7A2F4E8B6D10}
AppName=TVForge
AppVersion={#MyAppVersion}
AppVerName=TVForge {#MyAppVersion}
AppPublisher=TVForge
AppComments=DVB-T / T2 / S / S2 and analogue TV test transmitter for HackRF
DefaultDirName={autopf}\TVForge
DefaultGroupName=TVForge
DisableProgramGroupPage=yes
LicenseFile=..\..\LICENSE
OutputBaseFilename=TVForge-{#MyAppVersion}-win64-setup
SetupIconFile=..\..\assets\tvforge.ico
UninstallDisplayIcon={app}\tvforge.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequiredOverridesAllowed=dialog
MinVersion=10.0

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "french"; MessagesFile: "compiler:Languages\French.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\TVForge"; Filename: "{app}\tvforge.exe"
Name: "{autodesktop}\TVForge"; Filename: "{app}\tvforge.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\tvforge.exe"; Description: "{cm:LaunchProgram,TVForge}"; Flags: nowait postinstall skipifsilent
