#ifndef Version
  #error Release version required
#endif
[Setup]
AppId=io.github.gyerchak.wisla
AppName=Wisła
AppVersion={#Version}
AppPublisher=Gyerchak
AppPublisherURL=https://github.com/Gyerchak/Wisla
DefaultDirName={localappdata}\Programs\Wisla
DefaultGroupName=Wisła
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
OutputDir=..\..\out
OutputBaseFilename=Wisla-{#Version}-windows-x64-setup
UninstallDisplayIcon={app}\wisla.exe
[Files]
Source: "..\..\portable\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion
[Icons]
Name: "{group}\Wisła"; Filename: "{app}\wisla.exe"
[Run]
Filename: "{app}\wisla.exe"; Description: "Play Wisła"; Flags: nowait postinstall skipifsilent
