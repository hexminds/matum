# tests/outpath/test.ps1 - build output path length diagnostics (TC-0149 / BUG-049)
# Verifies explicit -o / -c output paths and derived default artifact paths
# (assembly, ROM image, KEX image, object file, package interface/assembly)
# report explicit diagnostics above 2047 bytes instead of silently truncating
# or overflowing their buffers.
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

# outpath 全套校验 C11 src/main.c + src/platform/ 路径检长与 Windows MAX_PATH 提示（TC-0149～0151），
# L2 自举驱动按设计不承接 C11 驱动层路径检长。
if ($Compiler -match 'l2_stage3') {
    Write-Host "  [SKIP] outpath (C11 driver-only: l2_stage3 skipped)" -ForegroundColor DarkGray
    return @{ Passed = 0; Failed = 0; Total = 0; Results = @(); WorkDir = "" }
}

$longExplicit = "o" * 2048
$longAsm      = "c" * 2048
$asmAtLimit   = "a" * 2047

$TestCases = @(
    @{
        Name         = "outpath/o_output_path_too_long"
        File         = "tests/basics/HelloWorld.mtm"
        Type         = "compile_error"
        CompilerArgs = @("-S", "-o", $longExplicit)
        ExpectErrors = "-o: error: output file path is too long (2048 bytes, limit 2047 bytes)"
    }
    @{
        Name         = "outpath/c_asm_path_too_long"
        File         = "tests/basics/HelloWorld.mtm"
        Type         = "compile_error"
        CompilerArgs = @("-S", "-c", $longAsm)
        ExpectErrors = "-c: error: assembly file path is too long (2048 bytes, limit 2047 bytes)"
    }
    # Boundary: 2047 bytes is accepted by the length check and proceeds to the
    # write, which fails because the path cannot exist on disk.
    @{
        Name         = "outpath/c_asm_path_at_limit_write_fails"
        File         = "tests/basics/HelloWorld.mtm"
        Type         = "compile_error"
        CompilerArgs = @("-S", "-c", $asmAtLimit)
        ExpectErrors = "error: failed to write assembly file"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Build Output Paths"

function Add-OutpathResult {
    param(
        [hashtable]$Result,
        [string]$Name,
        [string]$Expected,
        [string]$Actual,
        [bool]$Pass,
        [long]$DurationMs,
        [string]$Command
    )
    if ($Pass) { $Result.Passed = $Result.Passed + 1 }
    else { $Result.Failed = $Result.Failed + 1 }
    $Result.Total = $Result.Total + 1
    $Result.Results = @($Result.Results) + @(@{
        Name           = $Name
        Type           = "compile_error"
        Expected       = $Expected
        Actual         = $Actual
        Status         = if ($Pass) { "PASS" } else { "FAIL" }
        Duration       = $DurationMs
        Source         = ""
        CompileCommand = $Command
        RunCommand     = ""
        Input          = ""
        CompileOutput  = $Actual
        Tokens         = ""
        Ast            = ""
        Ir             = ""
    })
    Write-Host ("  " + $Name + " ... " + $(if ($Pass) { "PASS" } else { "FAIL" })) -ForegroundColor $(if ($Pass) { "Green" } else { "Red" })
    if (-not $Pass) {
        Write-Host ("    expected: " + $Expected) -ForegroundColor DarkGray
        Write-Host ("    actual  : " + $Actual) -ForegroundColor DarkGray
    }
}

function Invoke-OutpathCase {
    param(
        [hashtable]$Result,
        [string]$Name,
        [string[]]$CliArgs,
        [string[]]$ExpectFragment,
        [string[]]$RejectFragment = @()
    )
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $raw = & $Compiler @CliArgs 2>&1
    $exit = $LASTEXITCODE
    $sw.Stop()
    $actual = ((@($raw) | ForEach-Object { "$_" }) -join "`n").Trim()
    $fragmentsOk = $true
    foreach ($frag in $ExpectFragment) {
        if (-not $actual.Contains($frag)) { $fragmentsOk = $false }
    }
    $rejectedOk = $true
    foreach ($frag in $RejectFragment) {
        if ($actual.Contains($frag)) { $rejectedOk = $false }
    }
    $pass = ($exit -ne 0 -and $fragmentsOk -and $rejectedOk)
    $expectedText = (@($ExpectFragment) -join " + ")
    if (@($RejectFragment).Count -gt 0) {
        $expectedText += " (reject: " + (@($RejectFragment) -join ", ") + ")"
    }
    Add-OutpathResult -Result $Result -Name $Name -Expected $expectedText `
        -Actual ("exit=$exit; " + $actual) -Pass $pass -DurationMs $sw.ElapsedMilliseconds `
        -Command ("matumc " + ($CliArgs -join " "))
}

# Derived default assembly path: 2044-byte input without .mtm extension reaches
# 2048 bytes after appending the platform extension. The length check runs
# before reading the source, so the input file need not exist.
$longInput = "x" * 2044
Invoke-OutpathCase -Result $result -Name "outpath/default_asm_path_too_long" `
    -CliArgs @("-S", $longInput) `
    -ExpectFragment "error: assembly file path is too long (2048 bytes, limit 2047 bytes)"

# Derived default KEX image: 2047-byte .mtm input keeps 2047 bytes for the
# default assembly name but the appended .kex name reaches 2051 bytes.
$longKexInput = ("k" * 2043) + ".mtm"
Invoke-OutpathCase -Result $result -Name "outpath/default_kex_path_too_long" `
    -CliArgs @("--target=x64-freestanding", "--format=kex", $longKexInput) `
    -ExpectFragment "error: KEX image path is too long (2051 bytes, limit 2047 bytes)"

# Package build: -c / -o directory prefix (2039 bytes) plus "/app.mtmi"
# (9 bytes) reaches 2048 bytes, so every unit interface/assembly path is
# rejected before any file is written.
$pkgManifest = Join-Path $RootDir "tests\multimod\pkg_ok\matum.toml"
$dummyOut = Join-Path $RootDir "build\_outpath_dummy.exe"
$longPkgC = ("d" * 2039) + "/out.asm"
Invoke-OutpathCase -Result $result -Name "outpath/package_interface_path_too_long" `
    -CliArgs @("--manifest", $pkgManifest, "-c", $longPkgC, "-o", $dummyOut) `
    -ExpectFragment "-c: error: interface file path is too long (2048 bytes, limit 2047 bytes)"

$longPkgO = ("e" * 2039) + "/out.exe"
Invoke-OutpathCase -Result $result -Name "outpath/package_output_path_too_long" `
    -CliArgs @("--manifest", $pkgManifest, "-o", $longPkgO) `
    -ExpectFragment "-o: error: interface file path is too long (2048 bytes, limit 2047 bytes)"

# BUG-050 / TC-0150: derived default executable name from a 2048-byte bare
# input basename. -c short path bypasses the default assembly derivation so the
# executable-name precheck is reached before reading the source.
$isWinOs = ($env:OS -eq "Windows_NT")
$longExeInput = "x" * 2048
$exeSuffixLen = if ($isWinOs) { 4 } else { 0 }
$exeNeed = $longExeInput.Length + $exeSuffixLen
Invoke-OutpathCase -Result $result -Name "outpath/tc0150_default_exe_path_too_long" `
    -CliArgs @("-c", "tc0150_no_write.asm", $longExeInput) `
    -ExpectFragment ("error: output file path is too long ($exeNeed bytes, limit 2047 bytes)")

# BUG-050 / TC-0150 (Windows MASM path): -o is 2038 'd' + "/out.exe" = 2046
# bytes, accepted by main's -o check, but the platform layer must append the
# temporary MASM working directory name (~25 bytes) and reject the overflow
# before creating anything (Windows only: Linux uses the GAS/tatum path).
if ($isWinOs) {
    $longOutDir = "d" * 2038
    $longOut = $longOutDir + "/out.exe"
    $dummyAsm = Join-Path $RootDir "build\_outpath_tc0150_dummy.asm"
    $hello = Join-Path $RootDir "tests\basics\HelloWorld.mtm"
    Invoke-OutpathCase -Result $result -Name "outpath/tc0150_masm_workdir_path_too_long" `
        -CliArgs @("-c", $dummyAsm, "-o", $longOut, $hello) `
        -ExpectFragment "error: temporary MASM working directory path is too long ("
}

# BUG-051 / TC-0151: Windows ANSI path limit (260 chars). Paths in the
# 260..2047-byte window pass main.c length checks and fail at the OS call; the
# failure point appends a hint line. No pre-rejection before the OS call, and
# short-path failures must not print the hint.
$hello151 = Join-Path $RootDir "tests\basics\HelloWorld.mtm"
$shortAsm151 = Join-Path $RootDir "build\_outpath_tc0151_short.asm"
$longDir300 = "w" * 300
$hintTail = "; Windows cannot open paths over 260 characters unless long-path support is enabled (LongPathsEnabled); enable it or use a shorter path"

# Input open failure: 300-byte nonexistent input, short -c so no default
# artifact derivation masks the read failure.
Invoke-OutpathCase -Result $result -Name "outpath/tc0151_input_open_fail_hint" `
    -CliArgs @("-S", "-c", $shortAsm151, ("p" * 300)) `
    -ExpectFragment @("error: cannot open file", ("hint: path is 300 bytes" + $hintTail))

# Assembly write failure: 308-byte nonexistent -c output path.
Invoke-OutpathCase -Result $result -Name "outpath/tc0151_assembly_write_fail_hint" `
    -CliArgs @("-S", "-c", ($longDir300 + "/out.asm"), $hello151) `
    -ExpectFragment @("error: failed to write assembly file", "hint: path is 308 bytes" + $hintTail)

# Package build: first unit "app" gives "<300>/app.mtmi" = 309 bytes.
$longPkgC151 = $longDir300 + "/out.asm"
$longPkgO151 = $longDir300 + "/out.exe"
Invoke-OutpathCase -Result $result -Name "outpath/tc0151_package_interface_write_fail_hint" `
    -CliArgs @("--manifest", $pkgManifest, "-c", $longPkgC151, "-o", $longPkgO151) `
    -ExpectFragment @("error: failed to write interface file", "hint: path is 309 bytes" + $hintTail)

# Config read failure: 300-byte stem + ".json" = 305 bytes.
Invoke-OutpathCase -Result $result -Name "outpath/tc0151_config_read_fail_hint" `
    -CliArgs @("--config", (("j" * 300) + ".json"), "-S", "-c", $shortAsm151, $hello151) `
    -ExpectFragment @("error: cannot read config file", "hint: path is 305 bytes" + $hintTail)

# Linker output failure: assembly is written to build/, the 308-byte exe path
# cannot be opened by the assembler/linker step, and the link failure branch
# hints on the output path.
$dummyAsm151 = Join-Path $RootDir "build\_outpath_tc0151_dummy.asm"
Invoke-OutpathCase -Result $result -Name "outpath/tc0151_link_output_fail_hint" `
    -CliArgs @("-c", $dummyAsm151, "-o", ($longDir300 + "/out.exe"), $hello151) `
    -ExpectFragment @("error: compilation failed", "hint: path is 308 bytes" + $hintTail)

# Negative control: a short-path write failure must not print the hint.
Invoke-OutpathCase -Result $result -Name "outpath/tc0151_short_path_failure_no_hint" `
    -CliArgs @("-S", "-c", "zz_no_such_dir_tc0151/out.asm", $hello151) `
    -ExpectFragment @("error: failed to write assembly file") `
    -RejectFragment @("hint:")

return $result
