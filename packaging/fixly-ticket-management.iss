; Inno Setup script for Fixly - Ticket Management.
; Run packaging/make-windows-release.ps1, which passes AppVersion, SourceDir and OutputDir.
#define AppName "Fixly - Ticket Management"

[Setup]
; Never change AppId: it is how a newer installer finds and upgrades the old version.
AppId={{7C5B0E0B-6E0A-4B0D-9A53-2F1D6B8E4C71}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=Fixly
AppPublisherURL=https://github.com/train2128/Fixly-Ticket-Management
AppSupportURL=https://github.com/train2128/Fixly-Ticket-Management/issues
AppUpdatesURL=https://github.com/train2128/Fixly-Ticket-Management/releases
VersionInfoVersion={#AppVersion}
DefaultDirName={autopf}\Fixly Ticket Management
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
LicenseFile=..\LICENSE
; Installs for the current user, with no administrator rights; the user can choose "all users".
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog commandline
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; Qt 6 needs Windows 10 1809 or newer.
MinVersion=10.0.17763
SetupIconFile=..\resources\icons\icon_colored.ico
UninstallDisplayIcon={app}\fixly.exe
UninstallDisplayName={#AppName}
OutputDir={#OutputDir}
OutputBaseFilename=Fixly-Ticket-Management-{#AppVersion}-windows-x64-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\fixly.exe"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\fixly.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\fixly.exe"; Description: "{cm:LaunchProgram,{#StringChange(AppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent

; The tickets in %APPDATA%\Fixly\Ticket Management are left alone when uninstalling.
