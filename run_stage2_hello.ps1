# run_stage2_hello.ps1 - Use stage2 to compile and run HelloWorld.mtm
# Usage: .\run_stage2_hello.ps1

$ErrorActionPreference = "Stop"
$Root = $PSScriptRoot
$BootDir = Join-Path $Root "bootstrap"

$VsRoot = "C:\Program Files\Microsoft Visual Studio\18\Enterprise"
$MsvcVer = "14.51.36231"
$SdkVer  = "10.0.26100.0"
$Msvc    = "$VsRoot\VC\Tools\MSVC\$MsvcVer"
$Sdk     = "${env:ProgramFiles(x86)}\Windows Kits\10"
$env:INCLUDE = @("$Msvc\include","$Sdk\Include\$SdkVer\ucrt","$Sdk\Include\$SdkVer\um","$Sdk\Include\$SdkVer\shared") -join ";"
$env:LIB = @("$Msvc\lib\x64","$Sdk\Lib\$SdkVer\ucrt\x64","$Sdk\Lib\$SdkVer\um\x64") -join ";"
$env:PATH = "$Msvc\bin\Hostx64\x64;$env:PATH"

Write-Host "[1] stage2.exe compiles HelloWorld.mtm -> hello.asm" -ForegroundColor Yellow
$src = Get-Content -Raw -Path tests\HelloWorld.mtm
$src | & "$BootDir\stage2.exe" | Out-File -FilePath "$BootDir\hello.asm" -Encoding ascii

Write-Host "[2] ml64 assembles hello.asm" -ForegroundColor Yellow
Push-Location $BootDir
& ml64.exe /nologo /c hello.asm
Pop-Location

Write-Host "[3] link -> hello.exe" -ForegroundColor Yellow
Push-Location $BootDir
& link.exe /nologo /subsystem:console /out:hello.exe hello.obj libcmt.lib libvcruntime.lib oldnames.lib kernel32.lib
Pop-Location

Write-Host "[4] run hello.exe" -ForegroundColor Yellow
Write-Host ""
& "$BootDir\hello.exe"
