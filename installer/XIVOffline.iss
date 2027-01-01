[Setup]
AppId={{082D60C2-FF9D-41B4-ADBA-A8FD6244D54A}
AppName=XIVHW Offline
AppVersion={#ReleaseVersion}
VersionInfoVersion={#ReleaseVersion}.0
AppPublisher=XIVHW Offline
AppSupportURL=https://github.com/{#Repository}
DefaultDirName={localappdata}\Programs\XIVHW Offline
DefaultGroupName=XIVHW Offline
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
WizardStyle=modern
SetupIconFile={#Stage}\launcher\mooglenyan.ico
UninstallDisplayIcon={app}\XIV_OFFLINE.exe
OutputBaseFilename=XIV_Offline_Setup_{#ReleaseVersion}
Compression=lzma2/fast
SolidCompression=yes
CloseApplications=no
RestartApplications=no
SetupMutex=Local\XIV_Offline_Setup
Uninstallable=not IsPortable
UsePreviousAppDir=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "german"; MessagesFile: "compiler:Languages\German.isl"
Name: "french"; MessagesFile: "compiler:Languages\French.isl"
Name: "japanese"; MessagesFile: "compiler:Languages\Japanese.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked
Name: "automatic"; Description: "Check GitHub for new releases on startup"; Check: IsFresh

[Files]
Source: "{#Stage}\launcher\XIV_worker.exe"; Flags: dontcopy
Source: "{#Stage}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\XIVHW Offline"; Filename: "{app}\XIV_OFFLINE.exe"; Check: not IsPortable
Name: "{autodesktop}\XIVHW Offline"; Filename: "{app}\XIV_OFFLINE.exe"; Tasks: desktopicon; Check: not IsPortable

[Run]
Filename: "{app}\XIV_OFFLINE.exe"; Description: "Launch XIVHW Offline"; Flags: postinstall nowait skipifsilent

[Code]
var Fresh, Locked, Rebuild: Boolean;

function IsPortable: Boolean;
begin
  Result := ExpandConstant('{param:PORTABLE|0}') = '1';
end;

function InitializeUninstall: Boolean;
begin
  Result := not CheckForMutexes('Local\XIV_Offline_Launcher,Local\XIV_Offline_Session,Local\XIV_Offline_Maintenance');
  if not Result then
    SuppressibleMsgBox('Close XIVHW Offline before uninstalling.', mbError, MB_OK, IDOK);
end;

function IsFresh: Boolean;
begin
  Result := not FileExists(ExpandConstant('{app}\package.txt'));
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Code: Integer;
  OldFormat: AnsiString;
begin
  Result := 'Close XIVHW Offline and all its services before updating.';
  if not Locked then begin
    if CheckForMutexes('Local\XIV_Offline_Maintenance') then exit;
    CreateMutex('Local\XIV_Offline_Maintenance');
    Locked := True;
  end;
  Fresh := IsFresh;
  Rebuild := False;
  if not Fresh then begin
    if LoadStringFromFile(ExpandConstant('{app}\navigation.version'), OldFormat) then
      Rebuild := Trim(String(OldFormat)) <> '{#NavigationVersion}'
    else Rebuild := True;
  end;
  ExtractTemporaryFile('XIV_worker.exe');
  Result := 'Could not prepare a backup. Close the launcher and game, check free space, and select an empty folder or an existing XIVHW Offline release.';
  if Exec(ExpandConstant('{tmp}\XIV_worker.exe'),
    'backup "' + ExpandConstant('{app}') + '" {#ReleaseVersion}',
    '', SW_HIDE, ewWaitUntilTerminated, Code) then
    if Code = 0 then Result := '';
end;

function ShortcutMatchesLauncher(const Shell: Variant; const ShortcutPath, Launcher: String): Boolean;
var
  Link: Variant;
  Target, Args: String;
begin
  Link := Shell.CreateShortcut(ShortcutPath);
  Target := Link.TargetPath;
  Args := Link.Arguments;
  Result := (CompareText(Target, Launcher) = 0) and (Args = '');
end;

procedure RemovePreviousShortcut(const Folder, Launcher: String);
var
  Shell: Variant;
  OldLink, NewLink: String;
begin
  OldLink := AddBackslash(Folder) + 'XIV Offline.lnk';
  NewLink := AddBackslash(Folder) + 'XIVHW Offline.lnk';
  if not (FileExists(OldLink) and FileExists(NewLink)) then exit;
  { Another project also uses the old name. Only remove our own duplicate. }
  try
    Shell := CreateOleObject('WScript.Shell');
    if ShortcutMatchesLauncher(Shell, OldLink, Launcher) and
       ShortcutMatchesLauncher(Shell, NewLink, Launcher) then
      DeleteFile(OldLink);
  except
    Log('Could not verify old shortcut. Leaving it in place.');
  end;
end;

procedure RemovePreviousShortcuts;
var
  Launcher: String;
begin
  if Fresh or IsPortable then exit;
  Launcher := ExpandConstant('{app}\XIV_OFFLINE.exe');
  RemovePreviousShortcut(ExpandConstant('{autoprograms}'), Launcher);
  RemovePreviousShortcut(ExpandConstant('{autodesktop}'), Launcher);
end;

procedure CurStepChanged(Step: TSetupStep);
begin
  if Step = ssPostInstall then begin
    if Fresh and not WizardIsTaskSelected('automatic') then begin
      ForceDirectories(ExpandConstant('{app}\local'));
      SaveStringToFile(ExpandConstant('{app}\local\updates-off'), '1', False);
    end;
    if Rebuild then DeleteFile(ExpandConstant('{app}\local\navigation.tsv'));
    RemovePreviousShortcuts;
  end;
end;
