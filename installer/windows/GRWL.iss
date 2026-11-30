; Inno Setup script for GRWL (Windows 10/11, 64-bit).
; Build: iscc /DMyVersion=0.1.0 /DBuildDir=C:\path\to\build installer\windows\GRWL.iss

#ifndef MyVersion
  #define MyVersion "0.1.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\..\build"
#endif
#define Art BuildDir + "\GRWL_artefacts\Release"

[Setup]
AppId={{9D551AF5-8371-4196-929D-36CE7ABFC115}
AppName=GRWL
AppVersion={#MyVersion}
AppPublisher=McEastland Media Group
DefaultDirName={autopf}\McEastland Media Group\GRWL
DefaultGroupName=GRWL
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir={#BuildDir}\installer
OutputBaseFilename=GRWL-{#MyVersion}-windows
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=GRWL

[Types]
Name: "full"; Description: "VST3 plugin and standalone app"
Name: "custom"; Description: "Choose what to install"; Flags: iscustom

[Components]
Name: "vst3"; Description: "GRWL VST3 plugin (for Ableton Live)"; Types: full custom; Flags: fixed
Name: "app";  Description: "GRWL standalone app"; Types: full

[Files]
; VST3 bundles go in the shared VST3 folder every DAW scans: C:\Program Files\Common Files\VST3
Source: "{#Art}\VST3\GRWL.vst3\*"; DestDir: "{commoncf64}\VST3\GRWL.vst3"; Components: vst3; Flags: recursesubdirs ignoreversion
Source: "{#Art}\Standalone\GRWL.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion

[Icons]
Name: "{group}\GRWL"; Filename: "{app}\GRWL.exe"; Components: app
Name: "{group}\Uninstall GRWL"; Filename: "{uninstallexe}"

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\GRWL.vst3"
