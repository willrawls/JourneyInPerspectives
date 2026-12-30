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

function SetEnvironmentVariable(Name, Value: String): Boolean;
  external 'SetEnvironmentVariableW@kernel32.dll stdcall';

procedure InitializeWizard;
begin
  KeyPage := CreateInputQueryPage(wpSelectTasks, 'OpenAI API key (optional)',
    'Explore without a key or enable online analysis and writing.',
    'Leave blank to keep your current settings. A key you enter is saved as JIP_CHATGPT_TOKEN for your Windows account. Other programs running as you can read it. API usage may incur charges.');
  KeyPage.Add('API key:', True);
end;

procedure CurStepChanged(Step: TSetupStep);
var
  Key: String;
begin
  if Step <> ssPostInstall then Exit;
  Key := Trim(KeyPage.Values[0]);
  KeyPage.Values[0] := '';
  if Key = '' then Exit;
  if not RegWriteStringValue(HKCU, 'Environment', 'JIP_CHATGPT_TOKEN', Key) then
    MsgBox('Windows could not save the key. Set JIP_CHATGPT_TOKEN later in your user environment.', mbError, MB_OK)
  else
    SetEnvironmentVariable('JIP_CHATGPT_TOKEN', Key);
end;
