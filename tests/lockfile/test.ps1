# tests/lockfile/test.ps1 — matum.lock v1 parsing (TC-0030 / T-16 ①b)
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

# --- 错误路径：共享 runner 的 compile_error 断言（stderr 诊断匹配） ---
$TestCases = @(
    @{
        Name     = "lockfile/missing_version"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--lock", "tests/lockfile/missing_version.lock")
        ExpectErrors = "missing_version.lock:1: error: lock file must start with 'version = 1'"
    }
    @{
        Name     = "lockfile/bad_version"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--lock", "tests/lockfile/bad_version.lock")
        ExpectErrors = "bad_version.lock:1: error: unsupported lock format version '2' (expected 1)"
    }
    @{
        Name     = "lockfile/field_order"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--lock", "tests/lockfile/field_order.lock")
        ExpectErrors = "field_order.lock:6: error: field 'checksum' out of order (expected 'source')"
    }
    @{
        Name     = "lockfile/unknown_field"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--lock", "tests/lockfile/unknown_field.lock")
        ExpectErrors = "unknown_field.lock:6: error: unknown field 'license' in [[package]]"
    }
    @{
        Name     = "lockfile/missing_field"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--lock", "tests/lockfile/missing_field.lock")
        ExpectErrors = "missing_field.lock:3: error: field 'source' is missing in [[package]]"
    }
    @{
        Name     = "lockfile/dup_package"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--lock", "tests/lockfile/dup_package.lock")
        ExpectErrors = "dup_package.lock: error: duplicate package 'acme.json' version '1.2.3'"
    }
    @{
        Name     = "lockfile/unsorted"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--lock", "tests/lockfile/unsorted.lock")
        ExpectErrors = "unsorted.lock: error: packages must be sorted by (name, version)"
    }
    @{
        Name     = "lockfile/bad_checksum"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--lock", "tests/lockfile/bad_checksum.lock")
        ExpectErrors = "bad_checksum.lock: error: invalid checksum 'sha256:ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789'"
    }
    @{
        Name     = "lockfile/bad_source_registry"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--lock", "tests/lockfile/bad_source_registry.lock")
        ExpectErrors = "bad_source_registry.lock: error: invalid source 'registry:acme.json@1.2.3'"
    }
    @{
        Name     = "lockfile/bad_source_git"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--lock", "tests/lockfile/bad_source_git.lock")
        ExpectErrors = "bad_source_git.lock: error: invalid source 'git:https://example.com/util.git#abc1234'"
    }
    @{
        Name     = "lockfile/comment"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--lock", "tests/lockfile/comment.lock")
        ExpectErrors = "comment.lock:2: error: comments are not allowed in lock file"
    }
    @{
        Name     = "lockfile/no_blank"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--lock", "tests/lockfile/no_blank.lock")
        ExpectErrors = "no_blank.lock:2: error: expected exactly one blank line before [[package]]"
    }
    @{
        Name     = "lockfile/missing_file"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--lock", "tests/lockfile/no_such.lock")
        ExpectErrors = "no_such.lock: error: cannot read lock file"
    }
    @{
        Name     = "lockfile/with_source"
        File     = "tests/manifest/with_source.mtm"
        Type     = "run"
        CompilerArgs = @("--lock", "tests/lockfile/good.lock")
        ExpectOutput = "42"
    }
    # --- SL-04 / TC-0142：锁与清单共用 semver_parse 唯一校验器（C11 包管理驱动层，ADR-0042 C6） ---
    @{
        Name     = "lockfile/sl04_leading_zero"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        SkipCompiler = "l2_stage3"
        CompilerArgs = @("--lock", "tests/lockfile/sl04_leading_zero.lock")
        ExpectErrors = "sl04_leading_zero.lock: error: invalid package version '01.2.3'"
    }
    @{
        Name     = "lockfile/sl04_bad_pre"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        SkipCompiler = "l2_stage3"
        CompilerArgs = @("--lock", "tests/lockfile/sl04_bad_pre.lock")
        ExpectErrors = "sl04_bad_pre.lock: error: invalid package version '1.2.3-alpha_1'"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Lock File"

# --- 正常路径：--lock 单独使用时打印规范化摘要并退出 0。
# 与 tests/manifest 同法：runner 的 run 型断言的是产物程序 stdout，这里被测的是编译器 stdout。
$cliCases = @(
    @{
        Name         = "lockfile/good"
        Lock         = "tests/lockfile/good.lock"
        ExpectOutput = "version=1`npackage=acme.json 1.2.3 registry:acme.json sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
    }
    @{
        Name         = "lockfile/good_multi"
        Lock         = "tests/lockfile/good_multi.lock"
        ExpectOutput = "version=1`npackage=core.lib 0.1.0 local:../core sha256:1111111111111111111111111111111111111111111111111111111111111111`npackage=util.lib 2.0.0-rc1 git:https://example.com/util.git#0123456789abcdef0123456789abcdef01234567 sha256:2222222222222222222222222222222222222222222222222222222222222222"
    }
    @{
        Name         = "lockfile/empty"
        Lock         = "tests/lockfile/empty.lock"
        ExpectOutput = "version=1"
    }
)

$cliResults = @()
foreach ($c in $cliCases) {
    $lockPath = Join-Path $RootDir $c.Lock
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $raw = & $Compiler --lock $lockPath 2>&1
    $exit = $LASTEXITCODE
    $sw.Stop()

    $actual = (($raw | Out-String) -replace "`r`n", "`n").Trim()
    $expect = ($c.ExpectOutput -replace '`n', "`n").Trim()
    $pass = ($exit -eq 0 -and $actual -eq $expect)
    if ($pass) { $result.Passed++ } else { $result.Failed++ }
    $result.Total++

    $src = ""
    try { $src = [System.IO.File]::ReadAllText($lockPath, [System.Text.Encoding]::UTF8) } catch { }
    $cliResults += @{
        Name           = $c.Name
        Type           = "cli"
        Expected       = $expect -replace "`n", '\n'
        Actual         = $actual
        Status         = if ($pass) { "PASS" } else { "FAIL" }
        Duration       = $sw.ElapsedMilliseconds
        Source         = $src
        CompileCommand = "$Compiler --lock $($c.Lock)"
        RunCommand     = ""
        Input          = ""
        CompileOutput  = if ($pass) { "" } else { $actual }
        Tokens         = ""
        Ast            = ""
        Ir             = ""
    }
    $mark = if ($pass) { "PASS" } else { "FAIL" }
    $color = if ($pass) { "Green" } else { "Red" }
    Write-Host "  $($c.Name) ... $mark" -ForegroundColor $color
    if (-not $pass) {
        Write-Host "    expected: $expect" -ForegroundColor DarkGray
        Write-Host "    actual  : $actual (exit=$exit)" -ForegroundColor DarkGray
    }
}

$result.Results = @($result.Results) + $cliResults
return $result
