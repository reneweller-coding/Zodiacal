; Zodiacal -- the Windows installer (after Empyrean's Deploy\Empyrean.iss).
;
; Built by Deploy\build_release.ps1, which stages everything under dist\stage first and only then calls the
; compiler. Nothing in here reaches into a build tree: what is in the staging folder is exactly what gets
; installed, so the payload can be looked at before the setup is made.
;
;   ISCC.exe /DVersion=1.2.0 Deploy\Zodiacal.iss
;
; The binaries are linked against the static MSVC runtime and the static CUDA runtime: no redistributable, no DLL
; beside the executable. What the graphics card needs is NVIDIA's driver (its nvcuda.dll), which the setup looks
; for and does not bring. The grains come from Noctuary's sample library (about 100 GB), which this setup does not bring
; either: it says so when it finds none, and the README says where to get it.

#ifndef Version
  #define Version "1.2.0"
#endif
#define AppName "Zodiacal"
#define Publisher "Rene Weller"
#define Stage "..\dist\stage"

[Setup]
AppId={{5B1D472B-2F37-44D2-A3D8-54E785ED4670}
AppName={#AppName}
AppVersion={#Version}
AppVerName={#AppName} {#Version}
AppPublisher={#Publisher}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
LicenseFile={#Stage}\LICENSE.txt
OutputDir=..\dist
OutputBaseFilename={#AppName}-{#Version}-Setup
SetupIconFile={#Stage}\zodiacal.ico
UninstallDisplayIcon={app}\{#AppName}.exe
UninstallDisplayName={#AppName} {#Version}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; Machine-wide by default, because the VST3 belongs in the shared plug-in folder; "just for me" (or
; /CURRENTUSER) installs into the per-user folders. Every path below is an {auto...} one for that reason.
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=dialog commandline
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
VersionInfoVersion={#Version}
VersionInfoCompany={#Publisher}
VersionInfoDescription={#AppName} installer

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "de"; MessagesFile: "compiler:Languages\German.isl"

[CustomMessages]
en.CompStandalone=Standalone application
en.CompVst3=VST3 plug-in (for a DAW)
en.CompRender=Offline renderer (zodi_render, command line)
en.CompJourneys=Zodiacal Journeys (journeys into WAV, FLAC, Ogg Vorbis or MP3)
en.CompManual=Manual (PDF)
en.TaskDesktop=Create a desktop shortcut
en.NoAvx2=This processor reports no AVX2 support.%n%n{#AppName} is built for AVX2, which every x86-64 processor since 2013 has. Without it, it will not start.%n%nInstall anyway?
en.NoCuda=No NVIDIA driver with CUDA was found on this computer.%n%n{#AppName} computes its grains on an NVIDIA GeForce RTX card (20 series or newer). Without one it starts, but stays silent.%n%nInstall anyway?
de.CompStandalone=Eigenstaendiges Programm
de.CompVst3=VST3-Plugin (fuer eine DAW)
de.CompRender=Offline-Renderer (zodi_render, Kommandozeile)
de.CompJourneys=Zodiacal Journeys (Journeys als WAV, FLAC, Ogg Vorbis oder MP3)
de.CompManual=Handbuch (PDF)
de.TaskDesktop=Verknuepfung auf dem Desktop anlegen
de.NoAvx2=Dieser Prozessor meldet keine AVX2-Unterstuetzung.%n%n{#AppName} ist fuer AVX2 gebaut, das jeder x86-64-Prozessor seit 2013 hat. Ohne AVX2 startet es nicht.%n%nTrotzdem installieren?
de.NoCuda=Auf diesem Computer wurde kein NVIDIA-Treiber mit CUDA gefunden.%n%n{#AppName} berechnet seine Klangkoerner auf einer NVIDIA-GeForce-RTX-Karte (Serie 20 oder neuer). Ohne eine solche startet es, bleibt aber stumm.%n%nTrotzdem installieren?

en.NoLibrary={#AppName} plays the recordings of Noctuary's sample library, and none was found on this computer.%n%nWithout it {#AppName} starts, but stays silent. Noctuary's installer fetches it: choose the full library there (about 100 GB, free). The README says more.%n%nInstall anyway?
de.NoLibrary={#AppName} spielt die Aufnahmen aus Noctuarys Sample-Bibliothek, und auf diesem Computer wurde keine gefunden.%n%nOhne sie startet {#AppName}, bleibt aber stumm. Noctuarys Installer laedt sie: dort die ganze Bibliothek waehlen (etwa 100 GB, kostenlos). Mehr steht im README.%n%nTrotzdem installieren?

[Types]
Name: "full"; Description: "Full"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "standalone"; Description: "{cm:CompStandalone}"; Types: full custom; Flags: fixed
Name: "vst3";       Description: "{cm:CompVst3}";       Types: full custom
Name: "render";     Description: "{cm:CompRender}";     Types: full custom
Name: "journeys";   Description: "{cm:CompJourneys}";   Types: full custom
Name: "manual";     Description: "{cm:CompManual}";     Types: full custom

[Tasks]
Name: "desktopicon"; Description: "{cm:TaskDesktop}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked; Components: standalone

[InstallDelete]
; Before a single file is copied: what this installer itself put there, so an update leaves nothing stale
; behind (the lesson Noctuary paid for).
Type: filesandordirs; Name: "{autocf}\VST3\{#AppName}.vst3"
Type: files;          Name: "{app}\{#AppName}-Manual.pdf"

[Files]
Source: "{#Stage}\{#AppName}.exe";          DestDir: "{app}";  Flags: ignoreversion; Components: standalone
Source: "{#Stage}\zodiacal.ico";             DestDir: "{app}";  Flags: ignoreversion; Components: standalone
Source: "{#Stage}\README.txt";              DestDir: "{app}";  Flags: ignoreversion isreadme; Components: standalone
Source: "{#Stage}\LICENSE.txt";             DestDir: "{app}";  Flags: ignoreversion; Components: standalone
Source: "{#Stage}\SHA256SUMS.txt";          DestDir: "{app}";  Flags: ignoreversion; Components: standalone
Source: "{#Stage}\zodi_render.exe";      DestDir: "{app}";  Flags: ignoreversion; Components: render
Source: "{#Stage}\ZodiacalJourneys.exe"; DestDir: "{app}";  Flags: ignoreversion; Components: journeys
Source: "{#Stage}\{#AppName}-Manual.pdf";   DestDir: "{app}";  Flags: ignoreversion; Components: manual
Source: "{#Stage}\{#AppName}.vst3\*";       DestDir: "{autocf}\VST3\{#AppName}.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Components: vst3

[Icons]
Name: "{autoprograms}\{#AppName}";          Filename: "{app}\{#AppName}.exe"; IconFilename: "{app}\zodiacal.ico"
Name: "{autoprograms}\{#AppName} Manual";   Filename: "{app}\{#AppName}-Manual.pdf"; Components: manual
Name: "{autoprograms}\{#AppName} Journeys"; Filename: "{app}\ZodiacalJourneys.exe"; IconFilename: "{app}\zodiacal.ico"; Components: journeys
Name: "{autodesktop}\{#AppName}";           Filename: "{app}\{#AppName}.exe"; IconFilename: "{app}\zodiacal.ico"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppName}.exe"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent

[Code]
function IsProcessorFeaturePresent(Feature: Integer): Boolean;
  external 'IsProcessorFeaturePresent@kernel32.dll stdcall';

// Whether a folder holds Noctuary's library: as the program looks (Core/src/Catalog.cpp, holdsLibrary).
function HoldsLibrary(Dir: String): Boolean;
begin
  Result := (Dir <> '') and (DirExists(AddBackslash(Dir) + 'Textures') or DirExists(AddBackslash(Dir) + 'FieldRecordings'));
end;

// The same for one of the three folders the program knows, or for the folder a file library.folder in it names: Noctuary's
// setup and its settings write one when the library was put elsewhere (Core/include/granular/LibraryFolder.h).
function KnowsLibrary(Dir: String): Boolean;
var
  Lines: TArrayOfString;
  I: Integer;
begin
  Result := HoldsLibrary(Dir);
  if not Result and LoadStringsFromFile(AddBackslash(Dir) + 'library.folder', Lines) then
    for I := 0 to GetArrayLength(Lines) - 1 do
      if Copy(Trim(Lines[I]), 1, 1) <> '#' then
        Result := Result or HoldsLibrary(Trim(Lines[I]));
end;

// PF_AVX2_INSTRUCTIONS_AVAILABLE = 40: the host code is built for AVX2 (Simd.h). nvcuda.dll in System32: an
// NVIDIA driver with CUDA (the card's generation is the program's to judge; it names a card it has no code for).
function InitializeSetup(): Boolean;
begin
  Result := True;
  if not IsProcessorFeaturePresent(40) then
    Result := MsgBox(CustomMessage('NoAvx2'), mbConfirmation, MB_YESNO) = IDYES;
  if Result and not FileExists(ExpandConstant('{sys}\nvcuda.dll')) then
    Result := MsgBox(CustomMessage('NoCuda'), mbConfirmation, MB_YESNO) = IDYES;
  if Result and not HoldsLibrary(GetEnv('ZODIACAL_LIBRARY')) and not HoldsLibrary(GetEnv('AMBIENT_LIBRARY'))
     and not KnowsLibrary(ExpandConstant('{%USERPROFILE}\Documents\Noctuary'))
     and not KnowsLibrary(ExpandConstant('{commonappdata}\Noctuary')) and not KnowsLibrary(ExpandConstant('{localappdata}\Noctuary')) then
    Result := SuppressibleMsgBox(CustomMessage('NoLibrary'), mbInformation, MB_YESNO, IDYES) = IDYES;
end;
