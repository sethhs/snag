#define AppVersion "1.0.0"
#define Root ".."

[Setup]
AppId={{6C1F7A52-3B8E-4C1D-9E57-5A2B1C9D4E31}
AppName=Snag
AppVersion={#AppVersion}
AppPublisher=Snag
VersionInfoVersion={#AppVersion}
DefaultDirName={commoncf64}\VST3\Snag.vst3
DisableDirPage=yes
DisableWelcomePage=no
DisableProgramGroupPage=yes
#ifdef Preview
PrivilegesRequired=lowest
Compression=none
#else
Compression=lzma2/max
PrivilegesRequired=admin
#endif
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=Output
OutputBaseFilename=snag-installer-v{#AppVersion}
SolidCompression=yes
WizardStyle=modern dark includetitlebar hidebevels
WizardBackColor=#16110e
WizardImageBackColor=#16110e
WizardImageFile=art\side.bmp
WizardSmallImageFile=art\small.bmp
SetupIconFile=art\snag.ico
UninstallFilesDir={commonpf64}\Snag
UninstallDisplayIcon={commonpf64}\Snag\snag.ico
UninstallDisplayName=Snag (VST3 plugin)
UsedUserAreasWarning=no
CloseApplications=no

[InstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\TubeSampler.vst3"
Type: filesandordirs; Name: "{app}\Contents\Resources"
Type: files; Name: "{app}\unins*.*"

[Files]
Source: "{#Root}\build\Snag_artefacts\Release\VST3\Snag.vst3\*"; DestDir: "{app}"; Excludes: "engine"; Flags: recursesubdirs ignoreversion
Source: "{#Root}\engine\*"; DestDir: "{app}\Contents\Resources\engine"; Flags: recursesubdirs ignoreversion
Source: "stage\bin\*"; DestDir: "{app}\Contents\Resources\bin"; Flags: ignoreversion
Source: "THIRD-PARTY.txt"; DestDir: "{app}\Contents\Resources"; Flags: ignoreversion
Source: "art\snag.ico"; DestDir: "{commonpf64}\Snag"; Flags: ignoreversion

[Dirs]
Name: "{userdocs}\Image-Line\FL Studio\Audio\Snag"; Flags: uninsneveruninstall

[Icons]
Name: "{autoprograms}\Snag\Uninstall Snag"; Filename: "{uninstallexe}"; IconFilename: "{commonpf64}\Snag\snag.ico"
Name: "{autoprograms}\Snag\Snag samples"; Filename: "{userdocs}\Image-Line\FL Studio\Audio\Snag"

[UninstallDelete]
Type: filesandordirs; Name: "{app}"
Type: files; Name: "{userappdata}\Snag\yt-dlp.exe"

[Messages]
WelcomeLabel1=Snag
WelcomeLabel2=Paste a YouTube link (or drop an audio file) and Snag grabs the audio, finds the BPM and key, and lets you drag it straight into FL Studio.%n%nEverything it needs comes bundled. Close FL Studio before you continue.
FinishedLabel=Snag is installed.%n%nIn FL Studio: Options > Manage plugins > Find installed plugins, then add Snag from the plugin list (it's an effect, put it on any mixer track).

[Code]
function FLRunning(): Boolean;
var Locator, Wmi, Procs: Variant;
begin
  Locator := CreateOleObject('WbemScripting.SWbemLocator');
  Wmi := Locator.ConnectServer('', 'root\CIMV2', '', '');
  Procs := Wmi.ExecQuery('SELECT ProcessId FROM Win32_Process WHERE Name = "FL64.exe" OR Name = "FL.exe" OR Name = "ilbridge.exe"');
  Result := Procs.Count > 0;
end;

function WaitForFLClosed(): Boolean;
begin
  Result := True;
  while Result and FLRunning() do
    Result := MsgBox('FL Studio is open. Save your project, close FL Studio, then click OK.', mbInformation, MB_OKCANCEL) = IDOK;
end;

const UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{6C1F7A52-3B8E-4C1D-9E57-5A2B1C9D4E31}_is1';

var Uninstaller: String;

function InstalledUninstaller(): String;
begin
  Result := '';
  if RegQueryStringValue(HKLM64, UninstallKey, 'UninstallString', Result) then
    Result := RemoveQuotes(Result);
  if not FileExists(Result) then Result := '';
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var Code, I: Integer;
begin
  Result := '';
  if Uninstaller = '' then Exit;
  Exec(Uninstaller, '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART', '', SW_HIDE, ewWaitUntilTerminated, Code);
  for I := 1 to 100 do
  begin
    if not FileExists(Uninstaller) then Exit;
    Sleep(100);
  end;
end;

var ModePage: TInputOptionWizardPage; Leaving: Boolean;

function InitializeSetup(): Boolean;
begin
  Result := WaitForFLClosed();
  Uninstaller := InstalledUninstaller();
end;

procedure InitializeWizard();
begin
  if Uninstaller = '' then Exit;
  ModePage := CreateInputOptionPage(wpWelcome, 'Snag is already installed', 'What do you want to do with the copy on this PC?',
    'Your downloaded samples are kept either way.', True, False);
  ModePage.Add('Repair: Delete the current copy and install a fresh one');
  ModePage.Add('Uninstall: Remove Snag from this PC');
  ModePage.Values[0] := True;
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := (PageID = wpWelcome) and (Uninstaller <> '');
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var Code: Integer;
begin
  Result := True;
  if (ModePage <> nil) and (CurPageID = ModePage.ID) and ModePage.Values[1] then
  begin
    ShellExec('', Uninstaller, '', '', SW_SHOW, ewNoWait, Code);
    Leaving := True;
    WizardForm.Close;
    Result := False;
  end;
end;

procedure CancelButtonClick(CurPageID: Integer; var Cancel, Confirm: Boolean);
begin
  if Leaving then Confirm := False;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if (ModePage <> nil) and (CurPageID = ModePage.ID) then
    WizardForm.NextButton.Caption := 'Continue';
end;

function InitializeUninstall(): Boolean;
begin
  if UninstallSilent() then
    Result := not FLRunning()
  else
    Result := WaitForFLClosed();
end;
