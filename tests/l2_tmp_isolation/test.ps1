param(
    [string]$Compiler = "",
    [string]$RootDir = ""
)

$ErrorActionPreference = "Continue"

if (-not $RootDir) { $RootDir = Split-Path -Parent (Split-Path -Parent $PSScriptRoot) }
if (-not $Compiler) {
    $c = Join-Path $RootDir "build\matumc.exe"
    if (Test-Path $c) { $Compiler = $c }
    else { $Compiler = Join-Path $RootDir "matumc.exe" }
}

$Python = $null
foreach ($name in @("python", "python3", "py")) {
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { $Python = $cmd.Source; break }
}
if (-not $Python) {
    Write-Host "[skip] l2_tmp_isolation suite needs Python 3, not found in PATH." -ForegroundColor Yellow
    return @{ Passed = 0; Failed = 0; Total = 0; Results = @() }
}

$env:MATUM_COMPILER = $Compiler
$env:PYTHONIOENCODING = "utf-8"

$script = Join-Path $PSScriptRoot "test.py"
$lines = @(& $Python $script 2>&1)
$exit = $LASTEXITCODE
$text = @($lines | ForEach-Object { if ($_ -is [string]) { $_ } else { $_.ToString() } })
foreach ($l in $text) {
    if ($l.StartsWith("MATUM_TEST_JSON:")) { continue }
    Write-Host $l
}

$jsonLine = $text | Where-Object { $_.StartsWith("MATUM_TEST_JSON:") } | Select-Object -Last 1
if (-not $jsonLine) {
    Write-Host "  [fail] test.py produced no result (exit=$exit)" -ForegroundColor Red
    return @{ Passed = 0; Failed = 1; Total = 1; Results = @(
        @{ Name = "l2_tmp_isolation/harness"; Type = "l2_tmp_isolation"; Expected = "MATUM_TEST_JSON";
           Actual = "no result line"; Status = "FAIL"; Duration = 0; Source = "tests/l2_tmp_isolation/test.py";
           CompileCommand = "python test.py"; RunCommand = ""; Input = "";
           CompileOutput = ""; Tokens = ""; Ast = ""; Ir = "" }) }
}

$payload = $jsonLine.Substring("MATUM_TEST_JSON:".Length).Trim() | ConvertFrom-Json
$results = @()
foreach ($item in @($payload.Results)) {
    $row = @{}
    foreach ($prop in $item.PSObject.Properties) { $row[$prop.Name] = $prop.Value }
    $results += $row
}

return @{
    Passed  = [int]$payload.Passed
    Failed  = [int]$payload.Failed
    Total   = [int]$payload.Total
    Results = $results
    WorkDir = ""
}
