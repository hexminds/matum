# tests/manifest/test.ps1 — matum.toml restricted manifest parsing (TC-0029 / T-16 ①a)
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

# --- 错误路径：走共享 runner 的 compile_error 断言（stderr 诊断匹配） ---
$TestCases = @(
    @{
        Name     = "manifest/unknown_field"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/manifest/unknown_field.toml")
        ExpectErrors = "unknown_field.toml:5: error: unknown field 'bogus'"
    }
    @{
        Name     = "manifest/bad_value"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/manifest/bad_value.toml")
        ExpectErrors = "bad_value.toml:4: error: field 'version' must be a string"
    }
    @{
        Name     = "manifest/missing_field"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/manifest/missing_field.toml")
        ExpectErrors = "missing_field.toml: error: missing required field 'version'"
    }
    @{
        Name     = "manifest/dup_field"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/manifest/dup_field.toml")
        ExpectErrors = "dup_field.toml:3: error: duplicate field 'name'"
    }
    @{
        Name     = "manifest/bad_semver"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/manifest/bad_semver.toml")
        ExpectErrors = "bad_semver.toml:4: error: invalid semantic version '1.2'"
    }
    @{
        Name     = "manifest/bad_ident"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/manifest/bad_ident.toml")
        ExpectErrors = "bad_ident.toml:2: error: invalid package name '9bad'"
    }
    @{
        Name     = "manifest/with_source"
        File     = "tests/manifest/with_source.mtm"
        Type     = "run"
        CompilerArgs = @("--manifest", "tests/manifest/good.toml")
        ExpectOutput = "42"
    }
    @{
        Name     = "manifest/missing_file"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/manifest/no_such.toml")
        ExpectErrors = "no_such.toml: error: cannot read manifest file"
    }
    @{
        Name     = "manifest/dup_deps"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/manifest/dup_deps.toml")
        ExpectErrors = "dup_deps.toml:6: error: duplicate field 'dependencies'"
    }
    @{
        Name     = "manifest/bad_id"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/manifest/bad_id.toml")
        ExpectErrors = "bad_id.toml:3: error: invalid package id 'nodot'"
    }
    @{
        Name     = "manifest/array_value"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/manifest/array_value.toml")
        ExpectErrors = "array_value.toml:2: error: field 'name' must be a string"
    }
    # --- SL-04 / TC-0142：清单与锁共用 semver_parse 唯一校验器（C11 包管理驱动层，ADR-0042 C6） ---
    @{
        Name     = "manifest/sl04_leading_zero"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        SkipCompiler = "l2_stage3"
        CompilerArgs = @("--manifest", "tests/manifest/sl04_leading_zero.toml")
        ExpectErrors = "sl04_leading_zero.toml:4: error: invalid semantic version '01.2.3'"
    }
    @{
        Name     = "manifest/sl04_overflow"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        SkipCompiler = "l2_stage3"
        CompilerArgs = @("--manifest", "tests/manifest/sl04_overflow.toml")
        ExpectErrors = "sl04_overflow.toml:4: error: invalid semantic version '999999999999.0.0'"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Manifest"

# --- 正常/边界路径：--manifest 单独使用时打印规范化字段并退出 0。
# runner 的 run 型断言的是「产物程序的 stdout」，而这里被测的是编译器自身的
# stdout，故按 tests/basics 的既有做法在本套件内补断言（TC-0029 卡实现要点 5）。
$cliCases = @(
    @{
        Name         = "manifest/good"
        Manifest     = "tests/manifest/good.toml"
        ExpectOutput = "name=hello`nid=demo.hello`nversion=1.2.3`ndeps=0"
    }
    @{
        Name         = "manifest/with_deps"
        Manifest     = "tests/manifest/with_deps.toml"
        ExpectOutput = "name=app`nid=demo.app`nversion=0.1.0`ndeps=2"
    }
    @{
        Name         = "manifest/comments"
        Manifest     = "tests/manifest/comments.toml"
        ExpectOutput = "name=spaced`nid=t.spaced`nversion=2.0.0`ndeps=0"
    }
    @{
        Name         = "manifest/empty_deps"
        Manifest     = "tests/manifest/empty_deps.toml"
        ExpectOutput = "name=nodeps`nid=d.nodeps`nversion=0.1.0`ndeps=0"
    }
)

$cliResults = @()
foreach ($c in $cliCases) {
    $manifestPath = Join-Path $RootDir $c.Manifest
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $raw = & $Compiler --manifest $manifestPath 2>&1
    $exit = $LASTEXITCODE
    $sw.Stop()

    $actual = (($raw | Out-String) -replace "`r`n", "`n").Trim()
    $expect = ($c.ExpectOutput -replace '`n', "`n").Trim()
    $pass = ($exit -eq 0 -and $actual -eq $expect)
    if ($pass) { $result.Passed++ } else { $result.Failed++ }
    $result.Total++

    $src = ""
    try { $src = [System.IO.File]::ReadAllText($manifestPath, [System.Text.Encoding]::UTF8) } catch { }
    $cliResults += @{
        Name           = $c.Name
        Type           = "cli"
        Expected       = $expect -replace "`n", '\n'
        Actual         = $actual
        Status         = if ($pass) { "PASS" } else { "FAIL" }
        Duration       = $sw.ElapsedMilliseconds
        Source         = $src
        CompileCommand = "$Compiler --manifest $($c.Manifest)"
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
