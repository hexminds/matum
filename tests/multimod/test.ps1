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

# TC-0043: .mtmi interface file emission & determinism test
$mtmiDir = Join-Path $RootDir "build\_multimod_mtmi_tmp"
if (Test-Path $mtmiDir) { Remove-Item $mtmiDir -Recurse -Force -ErrorAction SilentlyContinue }
New-Item -ItemType Directory -Path $mtmiDir -Force | Out-Null
$mtmiExe = Join-Path $mtmiDir "pkg_ok.exe"
$mtmiAsm = Join-Path $mtmiDir "pkg_ok.asm"
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$mOut = & $Compiler --manifest $pkgManifest -c $mtmiAsm -o $mtmiExe 2>&1
$mExit = $LASTEXITCODE
$coreMtmi = Join-Path $mtmiDir "core_mod.mtmi"
$appMtmi = Join-Path $mtmiDir "app.mtmi"
$coreAsm = Join-Path $mtmiDir "core_mod.asm"
$appAsm = Join-Path $mtmiDir "app.asm"
$mtmiOk = $false
$mtmiActual = ""
if ($mExit -eq 0 -and (Test-Path $coreMtmi) -and (Test-Path $appMtmi) -and (Test-Path $coreAsm) -and (Test-Path $appAsm)) {
    $coreText = [System.IO.File]::ReadAllText($coreMtmi, [System.Text.Encoding]::UTF8)
    $appText = [System.IO.File]::ReadAllText($appMtmi, [System.Text.Encoding]::UTF8)
    $hasExports = ($coreText -match "core_compute") -and ($coreText -match "Pair") -and ($appText -match "main")
    $noPrivate = -not ($coreText -match "helper_add") -and -not ($coreText -match "secret_bias")
    $mtmiOk = $hasExports -and $noPrivate
    $mtmiActual = "core.mtmi=$($coreText.Length)B, app.mtmi=$($appText.Length)B, exports=$hasExports, noPrivate=$noPrivate"
} else {
    $mtmiActual = "exit=$mExit coreMtmi=$(Test-Path $coreMtmi) appMtmi=$(Test-Path $appMtmi) coreAsm=$(Test-Path $coreAsm) appAsm=$(Test-Path $appAsm) out=$((($mOut|Out-String)).Trim())"
}
$sw.Stop()
if ($mtmiOk) { $result.Passed++ } else { $result.Failed++ }
$result.Total++
$result.Results = @($result.Results) + @(@{
    Name = "multimod/mtmi_emit"; Type = "cli"; Expected = "core_mod.mtmi & app.mtmi + per-module .asm"; Actual = $mtmiActual
    Status = if ($mtmiOk) { "PASS" } else { "FAIL" }; Duration = $sw.ElapsedMilliseconds; Source = ""
    CompileCommand = "$Compiler --manifest tests/multimod/pkg_ok/matum.toml -c $mtmiAsm -o $mtmiExe"
    RunCommand = ""; Input = ""; CompileOutput = $mtmiActual; Tokens = ""; Ast = ""; Ir = ""
})
Write-Host ("  multimod/mtmi_emit ... " + $(if ($mtmiOk) { "PASS" } else { "FAIL" })) -ForegroundColor $(if ($mtmiOk) { "Green" } else { "Red" })
if (-not $mtmiOk) { Write-Host "    actual: $mtmiActual" -ForegroundColor DarkGray }

# TC-0043: separate compilation + tatum & tatum-link multi-object linking
$oldTc = $env:MATUM_TOOLCHAIN
$env:MATUM_TOOLCHAIN = "tatum"
$tatumExe = Join-Path $mtmiDir "pkg_tatum.exe"
$tatumAsm = Join-Path $mtmiDir "pkg_tatum.asm"
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$tCompOut = & $Compiler --manifest $pkgManifest -c $tatumAsm -o $tatumExe 2>&1
$tCompExit = $LASTEXITCODE
$tActual = ""
$tRunExit = -1
if ($tCompExit -eq 0 -and (Test-Path $tatumExe)) {
    $tRunOut = & $tatumExe 2>&1
    $tRunExit = $LASTEXITCODE
    $tActual = (($tRunOut | Out-String) -replace "`r`n", "`n").Trim()
} else {
    $tActual = (($tCompOut | Out-String) -replace "`r`n", "`n").Trim()
}
$sw.Stop()
$env:MATUM_TOOLCHAIN = $oldTc
if (Test-Path $mtmiDir) { Remove-Item $mtmiDir -Recurse -Force -ErrorAction SilentlyContinue }

$tPass = ($tCompExit -eq 0 -and $tRunExit -eq 0 -and $tActual -eq "42")
if ($tPass) { $result.Passed++ } else { $result.Failed++ }
$result.Total++
$result.Results = @($result.Results) + @(@{
    Name = "multimod/tatum_separate_link"; Type = "run"; Expected = "42"; Actual = $tActual
    Status = if ($tPass) { "PASS" } else { "FAIL" }; Duration = $sw.ElapsedMilliseconds; Source = ""
    CompileCommand = "MATUM_TOOLCHAIN=tatum $Compiler --manifest tests/multimod/pkg_ok/matum.toml -c $tatumAsm -o $tatumExe"
    RunCommand = $tatumExe; Input = ""; CompileOutput = if ($tCompExit -eq 0) { "" } else { $tActual }
    Tokens = ""; Ast = ""; Ir = ""
})
Write-Host ("  multimod/tatum_separate_link ... " + $(if ($tPass) { "PASS" } else { "FAIL" })) -ForegroundColor $(if ($tPass) { "Green" } else { "Red" })
if (-not $tPass) { Write-Host "    actual: $tActual (compExit=$tCompExit, runExit=$tRunExit)" -ForegroundColor DarkGray }

# TC-0044: logical namespace decoupling + contextual use + cross-module global
$nsManifest = Join-Path $RootDir "tests\multimod\ns_use\matum.toml"
$nsDir = Join-Path $RootDir "build\_multimod_ns_tmp"
if (Test-Path $nsDir) { Remove-Item $nsDir -Recurse -Force -ErrorAction SilentlyContinue }
New-Item -ItemType Directory -Path $nsDir -Force | Out-Null
$nsExe = Join-Path $nsDir "ns_use.exe"
$nsAsm = Join-Path $nsDir "ns_use.asm"
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$nsCompOut = & $Compiler --manifest $nsManifest -c $nsAsm -o $nsExe 2>&1
$nsCompExit = $LASTEXITCODE
$nsActual = ""
$nsRunExit = -1
if ($nsCompExit -eq 0 -and (Test-Path $nsExe)) {
    $nsRunOut = & $nsExe 2>&1
    $nsRunExit = $LASTEXITCODE
    $nsActual = (($nsRunOut | Out-String) -replace "`r`n", "`n").Trim()
} else {
    $nsActual = (($nsCompOut | Out-String) -replace "`r`n", "`n").Trim()
}
$sw.Stop()
if (Test-Path $nsDir) { Remove-Item $nsDir -Recurse -Force -ErrorAction SilentlyContinue }

$nsPass = ($nsCompExit -eq 0 -and $nsRunExit -eq 0 -and $nsActual -eq "27")
if ($nsPass) { $result.Passed++ } else { $result.Failed++ }
$result.Total++
$result.Results = @($result.Results) + @(@{
    Name = "multimod/namespace_use"; Type = "run"; Expected = "27"; Actual = $nsActual
    Status = if ($nsPass) { "PASS" } else { "FAIL" }; Duration = $sw.ElapsedMilliseconds; Source = ""
    CompileCommand = "$Compiler --manifest tests/multimod/ns_use/matum.toml -c $nsAsm -o $nsExe"
    RunCommand = $nsExe; Input = ""; CompileOutput = if ($nsCompExit -eq 0) { "" } else { $nsActual }
    Tokens = ""; Ast = ""; Ir = ""
})
Write-Host ("  multimod/namespace_use ... " + $(if ($nsPass) { "PASS" } else { "FAIL" })) -ForegroundColor $(if ($nsPass) { "Green" } else { "Red" })
if (-not $nsPass) { Write-Host "    actual: $nsActual (compExit=$nsCompExit, runExit=$nsRunExit)" -ForegroundColor DarkGray }

return $result
