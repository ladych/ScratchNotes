; Windows installer of Scratch Notes (AP11, issue #58), built with Inno Setup 6 by .github/workflows/release.yml:
;   iscc /DAppVersion=1.0.0 /DSourceDir=<Release folder> /DOutputDir=<folder> packaging\windows\ScratchNotes.iss
; The program is linked statically against the MSVC runtime, so no redistributable is needed.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\build\src\ScratchNotes_artefacts\Release"
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif

#define AppName "Scratch Notes"
#define AppExe "Scratch Notes.exe"

[Setup]
AppId={{5DA30733-67AF-4E48-B4B4-9936B571472C}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=ladych
AppPublisherURL=https://github.com/ladych/ScratchNotes
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
LicenseFile=..\..\LICENSE
OutputDir={#OutputDir}
OutputBaseFilename=ScratchNotes-{#AppVersion}-Setup
SetupIconFile=ScratchNotes.ico
UninstallDisplayIcon={app}\{#AppExe}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequiredOverridesAllowed=dialog
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "german"; MessagesFile: "compiler:Languages\German.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Excludes: "*.pdb,*.lib,*.exp"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{group}\{cm:UninstallProgram,{#AppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent
