# tests/multimod/test.ps1 — T-16 Slice 2: multi-file modules, DAG & 3-tier visibility (TC-0042)
param(
    [string]$Compiler = "",
    [string]$RootDir = ""
)

. "$PSScriptRoot\..\scripts\test_runner.ps1"

if (-not $RootDir) { $RootDir = Split-Path -Parent (Split-Path -Parent $PSScriptRoot) }
if (-not $Compiler) {
    $c = Join-Path $RootDir "build\matumc.exe"
    if (Test-Path $c) { $Compiler = $c }
    else { $Compiler = Join-Path $RootDir "matumc.exe" }
}

$TestCases = @(
    @{
        Name         = "multimod/cycle"
        File         = "tests/manifest/empty.mtm"
        Type         = "compile_error"
        CompilerArgs = @("--manifest", "tests/multimod/cycle/matum.toml")
        ExpectErrors = "cyclic module dependency"
    }
    @{
        Name         = "multimod/dup_source"
        File         = "tests/manifest/empty.mtm"
        Type         = "compile_error"
        CompilerArgs = @("--manifest", "tests/multimod/dup_source/matum.toml")
        ExpectErrors = "duplicate source"
    }
    @{
        Name         = "multimod/missing_dep"
        File         = "tests/manifest/empty.mtm"
        Type         = "compile_error"
        CompilerArgs = @("--manifest", "tests/multimod/missing_dep/matum.toml")
        ExpectErrors = "unknown module dependency"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Multi-file Modules & Visibility"

$tmpDir = Join-Path $RootDir "build\_multimod_tmp"
if (-not (Test-Path $tmpDir)) { New-Item -ItemType Directory -Path $tmpDir -Force | Out-Null }

# Negative compile_error test without extra .mtm input file
$privManifest = Join-Path $RootDir "tests\multimod\priv_err\matum.toml"
$privExe = Join-Path $tmpDir "priv_err.exe"
$privAsm = Join-Path $tmpDir "priv_err.asm"
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$privOut = & $Compiler --manifest $privManifest -c $privAsm -o $privExe 2>&1
$privExit = $LASTEXITCODE
$sw.Stop()
$privActual = (($privOut | Out-String) -replace "`r`n", "`n").Trim()
$privPass = ($privExit -ne 0 -and $privActual -match "is private")
if ($privPass) { $result.Passed++ } else { $result.Failed++ }
$result.Total++
$result.Results = @($result.Results) + @(@{
    Name           = "multimod/private_cross_module"
    Type           = "compile_error"
    Expected       = "is private"
    Actual         = $privActual
    Status         = if ($privPass) { "PASS" } else { "FAIL" }
    Duration       = $sw.ElapsedMilliseconds
    Source         = ""
    CompileCommand = "$Compiler --manifest tests/multimod/priv_err/matum.toml -c $privAsm -o $privExe"
    RunCommand     = ""
    Input          = ""
    CompileOutput  = $privActual
    Tokens         = ""
    Ast            = ""
    Ir             = ""
})
Write-Host ("  multimod/private_cross_module ... " + $(if ($privPass) { "PASS" } else { "FAIL" })) -ForegroundColor $(if ($privPass) { "Green" } else { "Red" })
if (-not $privPass) {
    Write-Host "    actual: $privActual (exit=$privExit)" -ForegroundColor DarkGray
}

# Positive end-to-end build + run test for multi-file module & package visibility
$pkgManifest = Join-Path $RootDir "tests\multimod\pkg_ok\matum.toml"
$outExe = Join-Path $tmpDir "pkg_ok.exe"
$outAsm = Join-Path $tmpDir "pkg_ok.asm"
if (Test-Path $outExe) { Remove-Item $outExe -Force }

$sw = [System.Diagnostics.Stopwatch]::StartNew()
$compOut = & $Compiler --manifest $pkgManifest -c $outAsm -o $outExe 2>&1
$compExit = $LASTEXITCODE
$actual = ""
$runExit = -1
if ($compExit -eq 0 -and (Test-Path $outExe)) {
    $runOut = & $outExe 2>&1
    $runExit = $LASTEXITCODE
    $actual = (($runOut | Out-String) -replace "`r`n", "`n").Trim()
} else {
    $actual = (($compOut | Out-String) -replace "`r`n", "`n").Trim()
}
$sw.Stop()
if (Test-Path $tmpDir) { Remove-Item $tmpDir -Recurse -Force -ErrorAction SilentlyContinue }

$expect = "42"
$pass = ($compExit -eq 0 -and $runExit -eq 0 -and $actual -eq $expect)
if ($pass) { $result.Passed++ } else { $result.Failed++ }
$result.Total++

$src = ""
try { $src = [System.IO.File]::ReadAllText($pkgManifest, [System.Text.Encoding]::UTF8) } catch { }
$result.Results = @($result.Results) + @(@{
    Name           = "multimod/pkg_ok"
    Type           = "run"
    Expected       = $expect
    Actual         = $actual
    Status         = if ($pass) { "PASS" } else { "FAIL" }
    Duration       = $sw.ElapsedMilliseconds
    Source         = $src
    CompileCommand = "$Compiler --manifest tests/multimod/pkg_ok/matum.toml -c $outAsm -o $outExe"
    RunCommand     = $outExe
    Input          = ""
    CompileOutput  = if ($compExit -eq 0) { "" } else { $actual }
    Tokens         = ""
    Ast            = ""
    Ir             = ""
})

Write-Host ("  multimod/pkg_ok ... " + $(if ($pass) { "PASS" } else { "FAIL" })) -ForegroundColor $(if ($pass) { "Green" } else { "Red" })
if (-not $pass) {
    Write-Host "    expected: $expect" -ForegroundColor DarkGray
    Write-Host "    actual  : $actual (compExit=$compExit, runExit=$runExit)" -ForegroundColor DarkGray
}

return $result
