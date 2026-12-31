param([ValidatePattern('^\d+\.\d+\.\d+$')][string]$Version = '1.9.0')
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
function Invoke-BuildTool($tool, [string[]]$options) {
    & $tool @options
    if ($LASTEXITCODE) { throw "$tool failed with exit code $LASTEXITCODE" }
}
Invoke-BuildTool cmd.exe @('/d','/c','build.cmd','preview')
$compiler = 'build\compiler\tools\ISCC.exe'
if (!(Test-Path $compiler)) {
    Invoke-WebRequest 'https://api.nuget.org/v3-flatcontainer/tools.innosetup/6.7.3/tools.innosetup.6.7.3.nupkg' -OutFile build\compiler.zip
    if ((Get-FileHash build\compiler.zip).Hash -ne 'F780898E402FF80612CC8D9FCB8C6E02932BD1CB4C900FFDAA31F9341CFB49F4') { throw 'Compiler checksum mismatch' }
    Expand-Archive build\compiler.zip build\compiler
}
if ((Get-AuthenticodeSignature $compiler).Status -ne 'Valid') { throw 'Compiler signature check failed' }
$python = 'build\packenv\Scripts\python.exe'
if (!(Test-Path $python)) { Invoke-BuildTool python @('-m','venv','build\packenv') }
Invoke-BuildTool $python @('-m','pip','install','pyinstaller==6.22.3','reportlab==5.2.0','pypdf==7.4.2','pillow==13.0.0','charset-normalizer==3.5.3')
Invoke-BuildTool $python @('-m','unittest','test_interpret','test_sharing','test_story','test_updates','test_pictures','test_research')
Invoke-BuildTool $python @('-m','PyInstaller','--noconfirm','--log-level','WARN','--windowed','--noupx',
    '--name','JourneySupport','--icon',"$PWD\Journey.ico",'--add-data',"$PWD\Journey.ico;.",
    '--distpath','build\dist','--workpath','build\freeze','--specpath','build','library.pyw')
$notices = 'build\dist\JourneySupport\Notices'
New-Item -ItemType Directory -Path $notices -Force | Out-Null
$base = & $python -c 'import sys; print(sys.base_prefix)'
Copy-Item "$base\LICENSE.txt" "$notices\Python.txt"
Copy-Item "$base\tcl\tk8.6\license.terms" "$notices\Tk.txt"
foreach ($name in 'charset_normalizer','pypdf','pillow','reportlab') {
    Copy-Item "build\packenv\Lib\site-packages\$name-*.dist-info\licenses\LICENSE" "$notices\$name.txt"
}
Set-Content build\version.txt $Version -Encoding ascii
Invoke-BuildTool $compiler @('/Q',"/DVersion=$Version",'installer.iss')
Get-FileHash build\JourneyInPerspectivesSetup.exe | Format-List
