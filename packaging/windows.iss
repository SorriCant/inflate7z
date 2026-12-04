[Setup]
AppId={{4CDB6E2A-41BA-4C3E-8433-6FE86223E9B1}
AppName=Inflate7z
AppVersion=1.1.0
AppPublisher=SorriCant
AppPublisherURL=https://github.com/SorriCant/inflate7z
DefaultDirName={localappdata}\Programs\Inflate7z
DefaultGroupName=Inflate7z
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutDir}
OutputBaseFilename=Inflate7z-1.1.0-windows-x64-setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\Inflate7z.exe
ChangesAssociations=yes
[Files]
Source: "{#Payload}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion
[Icons]
Name: "{group}\Inflate7z"; Filename: "{app}\Inflate7z.exe"
[Registry]
Root: HKCU; Subkey: "Software\Classes\Applications\Inflate7z.exe\shell\open\command"; ValueType: string; ValueData: """{app}\Inflate7z.exe"" ""%1"""; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\Applications\Inflate7z.exe\SupportedTypes"; ValueType: string; ValueName: ".7z"; ValueData: ""; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\Applications\Inflate7z.exe\SupportedTypes"; ValueType: string; ValueName: ".zip"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\Applications\Inflate7z.exe\SupportedTypes"; ValueType: string; ValueName: ".rar"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\Applications\Inflate7z.exe\SupportedTypes"; ValueType: string; ValueName: ".tar"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\Applications\Inflate7z.exe\SupportedTypes"; ValueType: string; ValueName: ".gz"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\Applications\Inflate7z.exe\SupportedTypes"; ValueType: string; ValueName: ".tgz"; ValueData: ""
