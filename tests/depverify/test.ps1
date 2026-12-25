# tests/depverify/test.ps1 — manifest/lock consistency (TC-0033 / T-16 ①e)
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

# 范围约束（^1.2.3 等）比对属 C11 编译驱动层（TC-0136/0137，ADR-0042 C6 规定自举前端
# 不参与、任务卡禁止改动 compiler/src/*.mtm）。自举前端 l2_stage3 仍只接受精确 semver 或
# '*'，故范围相关用例带 SkipCompiler="l2_stage3"，在 L2 复验下跳过。

# --- 错误路径：共享 runner 的 compile_error 断言（stderr 诊断匹配，字面量子串）
# 素材行号固定：清单 dependencies 在第 5 行；锁第二条 [[package]] 在第 9 行。
$TestCases = @(
    @{
        Name     = "depverify/missing_entry"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depverify/missing_entry.toml",
                         "--verify-lock", "tests/depverify/missing_entry.lock")
        ExpectErrors = "missing_entry.toml:5: error: dependency 'math' has no entry in the lock file (source 'local:../math')"
    }
    @{
        Name     = "depverify/extra_entry"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depverify/extra_entry.toml",
                         "--verify-lock", "tests/depverify/extra_entry.lock")
        ExpectErrors = "extra_entry.lock:9: error: lock entry 'local:../math' is not required by the manifest"
    }
    @{
        Name     = "depverify/version_mismatch"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depverify/version_mismatch.toml",
                         "--verify-lock", "tests/depverify/version_mismatch.lock")
        ExpectErrors = "version_mismatch.toml:5: error: dependency 'json' requires version '1.2.3' but the lock pins '1.2.4'"
    }
    @{
        Name     = "depverify/dup_source"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depverify/dup_source.toml",
                         "--verify-lock", "tests/depverify/dup_source.lock")
        ExpectErrors = "dup_source.lock:9: error: two lock entries share source 'local:../math'"
    }
    @{
        # ADR-0042 D6/D8：锁钉住的版本不满足清单约束时报错
        Name     = "depverify/range_mismatch"
        SkipCompiler = "l2_stage3"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depverify/range_mismatch.toml",
                         "--verify-lock", "tests/depverify/range_mismatch.lock")
        ExpectErrors = "range_mismatch.toml:5: error: locked version '2.0.0' for 'acme.json' does not satisfy constraint '^1.2.3'"
    }
    @{
        # 先校验 spec 语法再比对：非法 spec 报 spec 诊断，而不是「锁里找不到」
        Name     = "depverify/bad_spec"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depverify/bad_spec.toml",
                         "--verify-lock", "tests/depverify/bad_spec.lock")
        ExpectErrors = "bad_spec.toml:5: error: invalid dependency spec 'registry:v1' for alias 'json': registry id must be of the form owner.name"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Manifest/Lock Verify"

# --- 正例 + CLI 契约：被测对象是编译器自身输出，在本套件内断言。
$cliCases = @(
    @{
        Name = "depverify/closure_cross_root_cycle"
        SkipCompiler = "l2_stage3"
        Args = @("--manifest", "tests/fetch/closure_cycle.toml", "--verify-lock", "tests/depverify/closure/cycle.lock", "--registry", "tests/resolve/registry")
        ExpectError = "circular dependency detected: acme.cyca -> acme.cycb -> acme.cyca"
    }
    @{
        Name = "depverify/closure_version_mismatch"
        SkipCompiler = "l2_stage3"
        Args = @("--manifest", "tests/fetch/closure.toml", "--verify-lock", "tests/depverify/closure/registry_bad_version.lock", "--registry", "tests/resolve/registry")
        ExpectError = "locked version '2.0.0' for 'acme.json' does not satisfy constraint '^1.2.3'"
    }
    @{
        Name = "depverify/closure_registry"
        SkipCompiler = "l2_stage3"
        Args = @("--manifest", "tests/fetch/closure.toml", "--verify-lock", "tests/depverify/closure/registry.lock", "--registry", "tests/resolve/registry")
        ExpectOutput = "dep=app source=registry:acme.app version=1.0.0`ndep=json source=registry:acme.json version=1.9.0`nverified=2"
    }
    @{
        Name = "depverify/closure_ok"
        SkipCompiler = "l2_stage3"
        Args = @("--manifest", "tests/depverify/closure/matum.toml", "--verify-lock", "tests/depverify/closure/ok.lock")
        ExpectOutput = "dep=app source=local:./app version=-`ndep=leaf source=local:../leaf version=-`nverified=2"
    }
    @{
        Name = "depverify/closure_missing"
        SkipCompiler = "l2_stage3"
        Args = @("--manifest", "tests/depverify/closure/matum.toml", "--verify-lock", "tests/depverify/closure/missing.lock")
        ExpectError = "dependency 'leaf' has no entry in the lock file (source 'local:../leaf')"
    }
    @{
        Name = "depverify/closure_extra"
        SkipCompiler = "l2_stage3"
        Args = @("--manifest", "tests/depverify/closure/matum.toml", "--verify-lock", "tests/depverify/closure/extra.lock")
        ExpectError = "lock entry 'local:other' is not required by the manifest"
    }
    @{
        Name         = "depverify/ok"
        Args         = @("--manifest", "tests/depverify/ok.toml",
                         "--verify-lock", "tests/depverify/ok.lock")
        ExpectOutput = "dep=math source=local:../math version=-`ndep=json source=registry:acme.json version=1.2.3`nverified=2"
    }
    @{
        # 省略 @version 等价于 *，锁里 1.9.0 应被接受
        Name         = "depverify/star"
        Args         = @("--manifest", "tests/depverify/star.toml",
                         "--verify-lock", "tests/depverify/star.lock")
        ExpectOutput = "dep=json source=registry:acme.json version=1.9.0`nverified=1"
    }
    @{
        # 清单短 rev 与锁里 40 位 rev 不比 rev，只比 git url
        Name         = "depverify/git_ok"
        Args         = @("--manifest", "tests/depverify/git_ok.toml",
                         "--verify-lock", "tests/depverify/git_ok.lock")
        ExpectOutput = "dep=git source=git:https://example.com/a.git version=-`nverified=1"
    }
    @{
        # ADR-0042 D4：锁钉住的版本落在清单约束内即通过
        Name         = "depverify/range_ok"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/depverify/range_ok.toml",
                         "--verify-lock", "tests/depverify/range_ok.lock")
        ExpectOutput = "dep=json source=registry:acme.json version=1.2.3`nverified=1"
    }
    @{
        Name          = "depverify/requires_manifest"
        Args          = @("--verify-lock", "tests/depverify/ok.lock")
        ExpectError   = "error: --verify-lock requires --manifest <file>"
    }
)

$cliResults = @()
foreach ($c in $cliCases) {
    if ($c.ContainsKey("SkipCompiler") -and $c.SkipCompiler -and $Compiler -match $c.SkipCompiler) {
        Write-Host "  $($c.Name) ... [SKIP] (compiler skipped: $($c.SkipCompiler))" -ForegroundColor DarkGray
        continue
    }
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $raw = & $Compiler @($c.Args) 2>&1
    $exit = $LASTEXITCODE
    $sw.Stop()

    $actual = (($raw | Out-String) -replace "`r`n", "`n").Trim()
    if ($c.ContainsKey("ExpectError")) {
        $expect = $c.ExpectError
        $pass = ($exit -ne 0 -and $actual.Contains($expect))
    } else {
        $expect = ($c.ExpectOutput -replace '`n', "`n").Trim()
        $pass = ($exit -eq 0 -and $actual -eq $expect)
    }
    if ($pass) { $result.Passed++ } else { $result.Failed++ }
    $result.Total++

    $cliResults += @{
        Name           = $c.Name
        Type           = "cli"
        Expected       = $expect -replace "`n", '\n'
        Actual         = $actual
        Status         = if ($pass) { "PASS" } else { "FAIL" }
        Duration       = $sw.ElapsedMilliseconds
        Source         = ""
        CompileCommand = "$Compiler $($c.Args -join ' ')"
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
