; Inno Setup script for TOXN (Windows 10/11, 64-bit).
; Build: iscc /DMyVersion=0.1.0 /DBuildDir=C:\path\to\build installer\windows\TOXN.iss

#ifndef MyVersion
  #define MyVersion "0.1.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\..\build"
#endif
#define Art BuildDir + "\TOXN_artefacts\Release"

[Setup]
AppId={{2554DB33-967E-48A8-8768-D54043AF9596}
AppName=TOXN
AppVersion={#MyVersion}
AppPublisher=McEastland Media Group
DefaultDirName={autopf}\McEastland Media Group\TOXN
DefaultGroupName=TOXN
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir={#BuildDir}\installer
OutputBaseFilename=TOXN-{#MyVersion}-windows
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=TOXN

[Types]
Name: "full"; Description: "VST3 plugin and standalone app"
Name: "custom"; Description: "Choose what to install"; Flags: iscustom

[Components]
Name: "vst3"; Description: "TOXN VST3 plugin (for Ableton Live)"; Types: full custom; Flags: fixed
Name: "app";  Description: "TOXN standalone app"; Types: full

[Files]
; VST3 bundles go in the shared VST3 folder every DAW scans: C:\Program Files\Common Files\VST3
Source: "{#Art}\VST3\TOXN.vst3\*"; DestDir: "{commoncf64}\VST3\TOXN.vst3"; Components: vst3; Flags: recursesubdirs ignoreversion
Source: "{#Art}\Standalone\TOXN.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion

[Icons]
Name: "{group}\TOXN"; Filename: "{app}\TOXN.exe"; Components: app
Name: "{group}\Uninstall TOXN"; Filename: "{uninstallexe}"

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\TOXN.vst3"
