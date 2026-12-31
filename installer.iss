#define AppName "Journey in Perspectives"
#define Exe "JourneyInPerspectives.exe"
[Setup]
AppId=JourneyInPerspectives
AppName={#AppName}
AppVersion={#Version}
VersionInfoVersion={#Version}
AppPublisher=William Rawls
AppUpdatesURL=https://alreadyhere.training/journeys/latest
DefaultDirName={localappdata}\Programs\JourneyInPerspectives
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
PrivilegesRequired=lowest
UninstallDisplayIcon={app}\{#Exe}
SetupIconFile=Journey.ico
OutputDir=build
OutputBaseFilename=JourneyInPerspectivesSetup
Compression=lzma2/fast
SolidCompression=yes
WizardStyle=modern
ChangesEnvironment=yes
UsePreviousTasks=no
CloseApplicationsFilter=JourneyInPerspectives.exe,JourneySupport.exe

[Tasks]
Name: desktop; Description: "Create a &desktop shortcut"; Flags: unchecked
Name: pin; Description: "Open Journey and ask Windows to &pin it to the taskbar"; Flags: unchecked

[Files]
Source: "build\version.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "build\preview\{#Exe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "build\dist\JourneySupport\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "Controls.html"; DestDir: "{app}"; Flags: ignoreversion
Source: "Journey.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "universe.json"; DestDir: "{app}"; Flags: ignoreversion
Source: "sketch.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "art\memory.jpg"; DestDir: "{app}\art"; Flags: ignoreversion
#define I
#sub AddScene
Source: "art\scene-{#I}.png"; DestDir: "{app}\art"; Flags: ignoreversion
#endsub
#for {I = 0; I < 10; I++} AddScene

[Icons]
Name: "{userprograms}\{#AppName}"; Filename: "{app}\{#Exe}"; WorkingDir: "{app}"
Name: "{userdesktop}\{#AppName}"; Filename: "{app}\{#Exe}"; WorkingDir: "{app}"; Tasks: desktop

[Run]
Filename: "{app}\{#Exe}"; Parameters: "--pin"; Tasks: pin; Flags: nowait skipifsilent
Filename: "{app}\{#Exe}"; Description: "Open {#AppName}"; Tasks: not pin; Flags: postinstall nowait skipifsilent

[Code]
var
  KeyPage: TInputQueryWizardPage;
  HasKey, HasDesktopLink: Boolean;

function SetEnvironmentVariable(Name, Value: String): Boolean;
  external 'SetEnvironmentVariableW@kernel32.dll stdcall';

function ReuseKey: Boolean;
var
  Value: String;
begin
  { A launch from inside Journey may inherit an older environment. }
  Value := Trim(GetEnv('JIP_CHATGPT_TOKEN'));
  Result := Value <> '';
  if Result then Exit;
  if not RegQueryStringValue(HKCU, 'Environment', 'JIP_CHATGPT_TOKEN', Value) then
    Value := '';
  if Trim(Value) = '' then
    if not RegQueryStringValue(HKLM, 'SYSTEM\CurrentControlSet\Control\Session Manager\Environment',
      'JIP_CHATGPT_TOKEN', Value) then Value := '';
  Result := Trim(Value) <> '';
  { Make the saved value available to the app launched by Setup. Never
    duplicate a machine key in the user's registry or fill the edit box. }
  if Result then SetEnvironmentVariable('JIP_CHATGPT_TOKEN', Value);
  Value := '';
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := ((PageID = wpSelectTasks) and HasDesktopLink) or
            ((PageID = KeyPage.ID) and HasKey);
end;

procedure InitializeWizard;
begin
  HasDesktopLink := FileExists(ExpandConstant('{userdesktop}\{#AppName}.lnk')) or
                    FileExists(ExpandConstant('{commondesktop}\{#AppName}.lnk'));
  HasKey := ReuseKey;
  KeyPage := CreateInputQueryPage(wpSelectTasks, 'OpenAI API key (optional)',
    'Explore without a key or enable online analysis and writing.',
    'Leave blank to keep your current settings. A key you enter is saved as JIP_CHATGPT_TOKEN for your Windows account. Other programs running as you can read it. API usage may incur charges.');
  KeyPage.Add('API key:', True);
  if ShouldSkipPage(KeyPage.ID) then Log('Skipping API key page');
  if ShouldSkipPage(wpSelectTasks) then Log('Skipping shortcut page');
end;

procedure CurStepChanged(Step: TSetupStep);
var
  Key: String;
begin
  if (Step <> ssPostInstall) or HasKey then Exit;
  Key := Trim(KeyPage.Values[0]);
  KeyPage.Values[0] := '';
  if Key = '' then Exit;
  if not RegWriteStringValue(HKCU, 'Environment', 'JIP_CHATGPT_TOKEN', Key) then
    MsgBox('Windows could not save the key. Set JIP_CHATGPT_TOKEN later in your user environment.', mbError, MB_OK)
  else
    SetEnvironmentVariable('JIP_CHATGPT_TOKEN', Key);
end;
