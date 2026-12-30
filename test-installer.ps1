Set-Location $PSScriptRoot
$ErrorActionPreference='Stop'
$folder=Join-Path $PWD 'build\Install Smoke'
$link='Journey in Perspectives.lnk'
$start=Join-Path ([Environment]::GetFolderPath('Programs')) $link
$desktop=Join-Path ([Environment]::GetFolderPath('Desktop')) $link
if((Test-Path $folder) -or (Test-Path $start) -or (Test-Path $desktop) -or (Test-Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\JourneyInPerspectives_is1')){throw 'Existing install'}
function Invoke-CheckedProcess($file,$arguments){
 $code=(Start-Process $file -ArgumentList $arguments -Wait -PassThru -WindowStyle Hidden).ExitCode
 "$file => $code"
 if($code){throw "exit $code"}
}
foreach($task in @('','desktop')){
 Invoke-CheckedProcess '.\build\JourneyInPerspectivesSetup.exe' "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /DIR=""$folder"" /TASKS=""$task"""
 try{
  if(!(Test-Path $start) -or ((Test-Path $desktop) -ne ($task -eq 'desktop'))){throw 'shortcut mismatch'}
  if((New-Object -ComObject WScript.Shell).CreateShortcut($start).TargetPath -ne "$folder\JourneyInPerspectives.exe"){throw 'wrong target'}
  if(!(Test-Path "$folder\Controls.html")){throw 'controls table missing'}
  if((Get-ChildItem "$folder\art" -Filter '*.png').Count -ne 10){throw 'art missing'}
  Invoke-CheckedProcess "$folder\JourneyInPerspectives.exe" '--test'
  Invoke-CheckedProcess "$folder\JourneySupport.exe" '--self-test'
  if($task -eq 'desktop'){
    # Exercise a second install with a process-only dummy, never a real key.
    $logPath=Join-Path $PWD 'build\upgrade-smoke.log'
    $sentinel='upgrade-test-'+[guid]::NewGuid().ToString('N')
    $setup=Start-Process '.\build\JourneyInPerspectivesSetup.exe' -Environment @{JIP_CHATGPT_TOKEN=$sentinel} -ArgumentList "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /DIR=""$folder"" /LOG=""$logPath""" -WindowStyle Hidden -Wait -PassThru
    if($setup.ExitCode){throw "Upgrade failed with exit $($setup.ExitCode)"}
    $logText=Get-Content -LiteralPath $logPath -Raw
    if(!$logText.Contains('Skipping API key page') -or !$logText.Contains('Skipping shortcut page')){throw 'Upgrade prompts not skipped'}
    if($logText.Contains($sentinel)){throw 'Test key leaked into setup log'}
    if(!(Test-Path $desktop) -or !(Test-Path $start)){throw 'Lost upgrade shortcuts'}
    if([Environment]::GetEnvironmentVariable('JIP_CHATGPT_TOKEN','User') -eq $sentinel){throw 'Temporary key persisted'}
    'Upgrade skips both prompts, preserves shortcuts and keeps the test key private'
  }
  if(!$task){Invoke-CheckedProcess "$folder\JourneyInPerspectives.exe" '--render-test'}
 }finally{Invoke-CheckedProcess "$folder\unins000.exe" '/VERYSILENT /NORESTART /SUPPRESSMSGBOXES'}
 if((Test-Path $start) -or (Test-Path $desktop)){throw 'shortcut cleanup failed'}
}
