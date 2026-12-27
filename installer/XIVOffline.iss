[Setup]
AppId={{082D60C2-FF9D-41B4-ADBA-A8FD6244D54A}
AppName=XIV Offline
AppVersion={#ReleaseVersion}
VersionInfoVersion={#ReleaseVersion}.0
AppPublisher=XIV Offline
AppSupportURL=https://github.com/{#Repository}
DefaultDirName={localappdata}\Programs\XIV Offline
DefaultGroupName=XIV Offline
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
Source: "{#Stage}\launcher\maintenance.ps1"; Flags: dontcopy
Source: "{#Stage}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\XIV Offline"; Filename: "{app}\XIV_OFFLINE.exe"; Check: not IsPortable
Name: "{autodesktop}\XIV Offline"; Filename: "{app}\XIV_OFFLINE.exe"; Tasks: desktopicon; Check: not IsPortable

[Run]
Filename: "{app}\XIV_OFFLINE.exe"; Description: "Launch XIV Offline"; Flags: postinstall nowait skipifsilent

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
    SuppressibleMsgBox('Close XIV Offline before uninstalling.', mbError, MB_OK, IDOK);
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
  Result := 'Close XIV Offline and all its services before updating.';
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
  ExtractTemporaryFile('maintenance.ps1');
  Result := 'Could not prepare a backup. Close the launcher and game, check free space, and select an empty folder or an existing XIV Offline release.';
  if Exec(ExpandConstant('{sys}\WindowsPowerShell\v1.0\powershell.exe'),
    '-NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File "' +
    ExpandConstant('{tmp}\maintenance.ps1') + '" -Root "' + ExpandConstant('{app}') +
    '" -Incoming {#ReleaseVersion}', '', SW_HIDE, ewWaitUntilTerminated, Code) then
    if Code = 0 then Result := '';
end;

procedure CurStepChanged(Step: TSetupStep);
begin
  if Step = ssPostInstall then begin
    if Fresh and not WizardIsTaskSelected('automatic') then begin
      ForceDirectories(ExpandConstant('{app}\local'));
      SaveStringToFile(ExpandConstant('{app}\local\updates-off'), '1', False);
    end;
    if Rebuild then DeleteFile(ExpandConstant('{app}\local\navigation.tsv'));
  end;
end;
