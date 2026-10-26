# matumc_boot.ps1 - Compile .mtm files using the bootstrapped stage2 compiler
# Usage: .\matumc_boot.ps1 <input.mtm> [-OutAsm file.asm] [-OutExe file.exe] [-Assemble]

param(
    [Parameter(Position=0)]
    [string]$InputFile,
    [string]$OutAsm,
    [string]$OutExe,
    [switch]$Assemble
)

$ErrorActionPreference = "Stop"
$Root = $PSScriptRoot
$Stage2 = Join-Path $Root "bootstrap\stage2.exe"

if (-not (Test-Path $Stage2)) {
    Write-Error "stage2.exe not found. Run .\bootstrap.ps1 first."
    exit 1
}

if (-not $InputFile) {
    Write-Error "Usage: .\matumc_boot.ps1 <input.mtm> [-OutAsm file.asm] [-OutExe file.exe] [-Assemble]"
    exit 1
}

if (-not (Test-Path $InputFile)) {
    Write-Error "Input file not found: $InputFile"
    exit 1
}

if (-not $OutAsm) {
    $Base = [System.IO.Path]::GetFileNameWithoutExtension($InputFile)
    $OutAsm = Join-Path (Get-Location) "$Base.asm"
}

Get-Content $InputFile -Raw | & $Stage2 | Out-File -Encoding ascii $OutAsm
Write-Host "Generated: $OutAsm"

if ($Assemble -or $OutExe) {
    $Msvc = "C:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Tools\MSVC\14.51.36231"
    $Sdk = "${env:ProgramFiles(x86)}\Windows Kits\10"
    $SdkVer = "10.0.26100.0"
    $env:INCLUDE = "$Msvc\include;$Sdk\Include\$SdkVer\ucrt;$Sdk\Include\$SdkVer\um;$Sdk\Include\$SdkVer\shared"
    $env:LIB = "$Msvc\lib\x64;$Sdk\Lib\$SdkVer\ucrt\x64;$Sdk\Lib\$SdkVer\um\x64"
    $env:PATH = "$Msvc\bin\Hostx64\x64;$env:PATH"

    $AsmDir = Split-Path $OutAsm -Parent
    $AsmBase = [System.IO.Path]::GetFileNameWithoutExtension($OutAsm)
    $ObjFile = Join-Path $AsmDir "$AsmBase.obj"

    Push-Location $AsmDir
    ml64 /nologo /c (Split-Path $OutAsm -Leaf)
    if ($LASTEXITCODE -ne 0) { Pop-Location; Write-Error "ml64 failed"; exit 1 }

    if (-not $OutExe) {
        $OutExe = Join-Path $AsmDir "$AsmBase.exe"
    }
    $OutExeLeaf = Split-Path $OutExe -Leaf
    link /nologo /subsystem:console "/out:$OutExeLeaf" "$AsmBase.obj" libcmt.lib libvcruntime.lib oldnames.lib kernel32.lib
    $LinkRc = $LASTEXITCODE
    Pop-Location
    if ($LinkRc -ne 0) { Write-Error "link failed"; exit 1 }

    Write-Host "Linked: $OutExe"
}
