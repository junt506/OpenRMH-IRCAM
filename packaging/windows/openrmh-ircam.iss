; SPDX-License-Identifier: MIT
; Copyright (c) 2026 qewave and contributors
;
; Inno Setup script for the cross-platform viewer (ircam-viewfinder.exe, Qt 6) on Windows (ADR-046). It installs
; next to the original's installer (installer\setup.iss): its own AppId, folder and menu entries.
; Build: packaging\windows\stage.ps1 (fills dist-qt\), then
;   "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" packaging\windows\openrmh-ircam.iss /DAppVersion=4.0.0-qewave.1

#ifndef AppVersion
  #define AppVersion "0.0.0-dev"
#endif
#define Staged "..\..\dist-qt"
#define ExeName "ircam-viewfinder.exe"

[Setup]
AppId={{5DF3DF05-DAFF-45A3-B6D3-34B3B2550B0B}
AppName=IRCAM Thermal Viewer (OpenRMH-IRCAM 4)
AppVersion={#AppVersion}
AppPublisher=OpenRMH-IRCAM contributors
AppPublisherURL=https://github.com/junt506/OpenRMH-IRCAM
AppSupportURL=https://github.com/junt506/OpenRMH-IRCAM/issues
VersionInfoDescription=IRCAM Thermal Viewer, cross-platform port
DefaultDirName={autopf}\OpenRMH-IRCAM 4
DefaultGroupName=IRCAM Thermal Viewer
UninstallDisplayIcon={app}\{#ExeName}
OutputDir=..\..\installer-out
OutputBaseFilename=OpenRMH-IRCAM-{#AppVersion}-qt-setup
Compression=lzma2
SolidCompression=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
LicenseFile=..\..\LICENSE
WizardStyle=modern

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a &desktop icon"; GroupDescription: "Additional icons:"; Flags: unchecked

[Files]
; Everything stage.ps1 collected except the runtime installer: the program, Qt, its QML modules and plugins, the
; licences, the manual.
Source: "{#Staged}\*"; Excludes: "vc_redist.x64.exe"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Staged}\vc_redist.x64.exe"; DestDir: "{tmp}"; Flags: deleteafterinstall skipifsourcedoesntexist

[Icons]
Name: "{group}\IRCAM Thermal Viewer"; Filename: "{app}\{#ExeName}"
Name: "{group}\IRCAM Thermal Viewer User Manual"; Filename: "{app}\IRCAMSoftwareManual.pdf"; Check: FileExists(ExpandConstant('{app}\IRCAMSoftwareManual.pdf'))
Name: "{group}\{cm:UninstallProgram,IRCAM Thermal Viewer}"; Filename: "{uninstallexe}"
Name: "{userdesktop}\IRCAM Thermal Viewer"; Filename: "{app}\{#ExeName}"; Tasks: desktopicon

[Run]
Filename: "{tmp}\vc_redist.x64.exe"; Parameters: "/install /quiet /norestart"; StatusMsg: "Installing the Microsoft Visual C++ Redistributable..."; Flags: waituntilterminated skipifdoesntexist
Filename: "{app}\{#ExeName}"; Description: "Start IRCAM Thermal Viewer"; Flags: nowait postinstall skipifsilent
