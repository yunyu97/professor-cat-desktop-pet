; Windows installer for a desktop pet (per user, no administrator rights needed).
; It appears under Settings > Apps > Installed apps, where it can be uninstalled.
; Installing over an older version closes it, uninstalls it in view, and keeps the settings.
;   ISCC /DApp=ProfessorCatLife /DAppName="Professor Cat" /DId=... /DAppVersion=2.0.0 /DOrg=ProfessorCat /DKey=Life
;        /DIcon=professor_cat.ico /DUrl=https://github.com/... packaging\windows\installer.iss
#define Exe App + ".exe"
#define Root "..\..\"
[Setup]
AppId={{{#Id}}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=Yulun Li
AppPublisherURL={#Url}
VersionInfoVersion={#AppVersion}
DefaultDirName={autopf}\{#AppName}
DisableProgramGroupPage=yes
DisableDirPage=auto
DisableReadyPage=no
PrivilegesRequired=lowest
OutputDir={#Root}installer
OutputBaseFilename={#App}-windows-setup
SetupIconFile={#Root}{#Icon}
UninstallDisplayIcon={app}\{#Exe}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Tasks]
Name: desktopicon; Description: "Create a desktop shortcut"
Name: startup; Description: "Start {#AppName} when I sign in to Windows"; Flags: unchecked

[Files]
Source: "{#Root}dist\{#App}\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
Source: "{#Root}third_party\webview2\LICENSE.txt"; DestDir: "{app}\licenses"; DestName: "WebView2.txt"; Flags: ignoreversion
Source: "{#Root}third_party\plutovg\LICENSE"; DestDir: "{app}\licenses"; DestName: "plutovg.txt"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#Exe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#Exe}"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "{#AppName}"; ValueData: """{app}\{#Exe}"""; Tasks: startup

[Run]
Filename: "{app}\{#Exe}"; Description: "Open {#AppName}"; Flags: nowait postinstall skipifsilent

[Code]
const
  RunKey = 'Software\Microsoft\Windows\CurrentVersion\Run';
  AppKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{{#Id}}_is1';
  Kept = 'Your music, settings and progress are kept.';
var
  Page: TOutputProgressWizardPage;
  OldVersion, OldFolder, OldUninstaller, Startup, Removed: String;

procedure FindOld;
begin
  OldVersion := ''; OldFolder := ''; OldUninstaller := '';
  if RegQueryStringValue(HKCU, AppKey, 'UninstallString', OldUninstaller) then begin
    OldUninstaller := RemoveQuotes(OldUninstaller);
    if not RegQueryStringValue(HKCU, AppKey, 'DisplayVersion', OldVersion) then OldVersion := '(unknown)';
    RegQueryStringValue(HKCU, AppKey, 'InstallLocation', OldFolder);
  end;
end;

procedure InitializeWizard;
begin
  FindOld;
  if not RegQueryStringValue(HKCU, RunKey, '{#AppName}', Startup) then Startup := '';
  Page := CreateOutputProgressPage('Removing the older version',
    'The older {#AppName} is uninstalled before the new one is installed. ' + Kept);
end;

function UpdateReadyMemo(Space, NewLine, UserInfo, Dir, SetupType, Components, Group, Tasks: String): String;
begin
  Result := '';
  if OldUninstaller <> '' then
    Result := 'Older version to uninstall first:' + NewLine + Space + '{#AppName} ' + OldVersion + NewLine +
      Space + Kept + NewLine + NewLine;
  Result := Result + 'New version to install:' + NewLine + Space + '{#AppName} {#AppVersion}' + NewLine + NewLine + Dir;
  if Tasks <> '' then Result := Result + NewLine + NewLine + Tasks;
end;

procedure Step(Text, Detail: String; Position: Integer);
begin
  Log(Text + ' ' + Detail);
  Page.SetText(Text, Detail);
  Page.SetProgress(Position, 3);
  if not WizardSilent then Sleep(900);
end;

procedure CloseApp;
var
  Code: Integer;
begin
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/F /IM "{#Exe}"', '', SW_HIDE, ewWaitUntilTerminated, Code);
  Sleep(500);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Code, I: Integer;
  Mode: String;
begin
  Result := '';
  FindOld;
  if OldUninstaller = '' then begin
    CloseApp;
    exit;
  end;
  Page.Show;
  try
    Step('Closing {#AppName}...', '', 1);
    CloseApp;
    Step('Uninstalling version ' + OldVersion + '...', OldFolder, 2);
    if FileExists(OldUninstaller) then begin
      { /SILENT shows the uninstaller's own progress window }
      if WizardSilent then Mode := '/VERYSILENT' else Mode := '/SILENT';
      if not Exec(OldUninstaller, Mode + ' /SUPPRESSMSGBOXES /NORESTART', '', SW_SHOW, ewWaitUntilTerminated, Code) then
        Code := -1;
      for I := 1 to 60 do begin
        if not RegKeyExists(HKCU, AppKey) and not FileExists(AddBackslash(OldFolder) + '{#Exe}') and
           not FileExists(OldUninstaller) then break;
        Sleep(500);
      end;
      if RegKeyExists(HKCU, AppKey) or FileExists(AddBackslash(OldFolder) + '{#Exe}') then begin
        Result := 'Version ' + OldVersion + ' could not be uninstalled. Remove it under Settings > Apps > Installed apps, then run this again.';
        exit;
      end;
    end;
    Removed := 'Version ' + OldVersion + ' was uninstalled first. ';
    Step('The older version is gone. ' + Kept, '', 3);
  finally
    Page.Hide;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  { uninstalling also removed "start when I sign in"; put it back if it was on }
  if (CurStep = ssPostInstall) and (Startup <> '') then
    RegWriteStringValue(HKCU, RunKey, '{#AppName}', '"' + ExpandConstant('{app}\{#Exe}') + '"');
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if (CurPageID = wpFinished) and (Removed <> '') then
    WizardForm.FinishedLabel.Caption := '{#AppName} {#AppVersion} is installed.' + #13#10#13#10 + Removed + Kept;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then begin
    CloseApp;
    RegDeleteValue(HKCU, RunKey, '{#AppName}');
  end;
  { asked only when a person uninstalls it; an upgrade keeps everything }
  if (CurUninstallStep = usPostUninstall) and not UninstallSilent then
    if MsgBox('Also delete your {#AppName} settings: music link, volume, progress and website sign-ins?' + #13#10#13#10 +
              'Choose No if you may install it again.', mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then begin
      RegDeleteKeyIncludingSubkeys(HKCU, 'Software\{#Org}\{#Key}');
      RegDeleteKeyIfEmpty(HKCU, 'Software\{#Org}');
      DelTree(ExpandConstant('{localappdata}\{#Org}\{#Key}'), True, True, True);
      RemoveDir(ExpandConstant('{localappdata}\{#Org}'));
    end;
end;
