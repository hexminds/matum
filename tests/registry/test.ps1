# tests/registry/test.ps1 — registry: 本地镜像获取 + 缓存骨架（TC-0035 / T-16 ①）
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

# ADR-0019 D3 口径下独立复算的源树摘要与缓存键（见 TC-0035 测试计划）
$sum1    = "sha256:601a9e6f4928a86aee055ff88b487b98c6334f590a5971562cd0e241f433b65a"
$sumAlt  = "sha256:f16c528cfa6f7c33756ea1420bbea674981363d44c9f4d93767b987e52d4e8e7"
$zeroSum = "sha256:0000000000000000000000000000000000000000000000000000000000000000"
$key1    = "registry-f21d65217863c84e"
$cache1  = ".matum/deps/$key1"

# TC-0147 / BUG-047：registry 根超过与下游对齐的 2047 字节上限时必须诊断，不得静默截断。
$tooLongRegistryRoot = "r" * 2048

# TC-0148 / BUG-048：--update-lock 显式锁路径超过 2047 字节上限时必须诊断，不得静默截断。
$tooLongLockPath = "l" * 2048

# 缓存根 = <manifest 所在目录>/.matum（本套件 manifest 与 test.ps1 同目录）
$cacheRoot = Join-Path $PSScriptRoot ".matum"

function Clear-Cache {
    if (Test-Path -LiteralPath $cacheRoot) {
        Remove-Item -LiteralPath $cacheRoot -Recurse -Force -ErrorAction SilentlyContinue
    }
}

# --- 错误路径：共享 runner 的 compile_error 断言（stderr 诊断匹配，字面量子串）
# 素材行号固定：dependencies 在第 6 行（见 tests/registry/*.toml 的统一头部）。
$TestCases = @(
    @{
        Name     = "registry/star_no_lock"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/registry/star_no_lock.toml", "--fetch")
        ExpectErrors = "star_no_lock.toml:6: error: dependency 'r': cannot resolve version '*' without a lock entry for 'acme.json'"
    }
    @{
        Name     = "registry/checksum_mismatch"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/registry/checksum_mismatch.toml", "--fetch", "--lock", "tests/registry/checksum_mismatch.lock")
        ExpectErrors = "checksum_mismatch.toml:6: error: checksum mismatch for 'registry:acme.json': expected '$zeroSum', got '$sum1'"
    }
    @{
        Name     = "registry/missing_ver"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/registry/missing_ver.toml", "--fetch")
        ExpectErrors = "missing_ver.toml:6: error: dependency 'r': registry source 'acme.json/9.9.9' does not exist"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Registry"

# --- 正常路径 + CLI 契约：被测对象是编译器自身的 stdout，故在本套件内断言
# （与 tests/fetch、tests/depverify 同法；runner 的 run 型断言的是产物程序输出）。
$cliCases = @(
    @{
        Name         = "registry/fetch"
        Args         = @("--manifest", "tests/registry/fetch.toml", "--fetch")
        ExpectOutput = "fetched=r source=registry:acme.json version=1.0.0 checksum=$sum1 cache=$cache1 lock=none"
    }
    @{
        Name         = "registry/star_locked"
        Args         = @("--manifest", "tests/registry/star_locked.toml", "--fetch", "--lock", "tests/registry/star_locked.lock")
        ExpectOutput = "fetched=r source=registry:acme.json version=1.0.0 checksum=$sum1 cache=$cache1 lock=ok"
    }
    @{
        Name         = "registry/lock_ok"
        Args         = @("--manifest", "tests/registry/lock_ok.toml", "--fetch", "--lock", "tests/registry/lock_ok.lock")
        ExpectOutput = "fetched=r source=registry:acme.json version=1.0.0 checksum=$sum1 cache=$cache1 lock=ok"
    }
    @{
        # 同参数跑两次：第二次命中缓存，前缀 cached= 且不重复复制（幂等）
        Name          = "registry/cached"
        Args          = @("--manifest", "tests/registry/fetch.toml", "--fetch")
        ExpectOutput  = "fetched=r source=registry:acme.json version=1.0.0 checksum=$sum1 cache=$cache1 lock=none"
        RunTwice      = $true
        SecondExpectOutput = "cached=r source=registry:acme.json version=1.0.0 checksum=$sum1 cache=$cache1 lock=none"
    }
    @{
        Name         = "registry/root_cli"
        Args         = @("--manifest", "tests/registry/root_cli.toml", "--fetch", "--registry", "tests/registry/altroot")
        ExpectOutput = "fetched=r source=registry:acme.json version=1.0.0 checksum=$sumAlt cache=$cache1 lock=none"
    }
    @{
        Name         = "registry/root_env"
        Args         = @("--manifest", "tests/registry/root_env.toml", "--fetch")
        Env          = @{ MATUM_REGISTRY = "tests/registry/altroot" }
        ExpectOutput = "fetched=r source=registry:acme.json version=1.0.0 checksum=$sumAlt cache=$cache1 lock=none"
    }
    @{
        Name         = "registry/root_config"
        Args         = @("--manifest", "tests/registry/root_config.toml", "--fetch", "--config", "tests/registry/root_config.json")
        ExpectOutput = "fetched=r source=registry:acme.json version=1.0.0 checksum=$sumAlt cache=$cache1 lock=none"
    }
    @{
        # TC-0147 / BUG-047：--registry 超 2047 字节，五处入口统一由 C11 main.c 检长诊断。
        Name         = "registry/tc0147_cli_registry_fetch_too_long"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/registry/fetch.toml", "--fetch", "--registry", $tooLongRegistryRoot)
        ExpectError  = "--registry: error: registry root is too long (2048 bytes, limit 2047 bytes)"
    }
    @{
        Name         = "registry/tc0147_env_registry_resolve_too_long"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/resolve/star_locked.toml", "--resolve")
        Env          = @{ MATUM_REGISTRY = $tooLongRegistryRoot }
        ExpectError  = "MATUM_REGISTRY: error: registry root is too long (2048 bytes, limit 2047 bytes)"
    }
    @{
        Name         = "registry/tc0147_locked_registry_too_long"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/registry/lock_ok.toml", "--fetch", "--locked", "--lock", "tests/registry/lock_ok.lock", "--registry", $tooLongRegistryRoot)
        ExpectError  = "--registry: error: registry root is too long (2048 bytes, limit 2047 bytes)"
    }
    @{
        Name         = "registry/tc0147_verify_lock_registry_too_long"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/registry/lock_ok.toml", "--verify-lock", "tests/registry/lock_ok.lock", "--registry", $tooLongRegistryRoot)
        ExpectError  = "--registry: error: registry root is too long (2048 bytes, limit 2047 bytes)"
    }
    @{
        Name         = "registry/tc0147_update_lock_registry_too_long"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/registry/fetch.toml", "--update-lock", "--registry", $tooLongRegistryRoot)
        ExpectError  = "--registry: error: registry root is too long (2048 bytes, limit 2047 bytes)"
    }
    @{
        Name         = "registry/tc0147_config_registry_too_long"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/registry/fetch.toml", "--fetch", "--config", "tests/registry/tc0147_registry_root_too_long.json")
        ExpectError  = "tests/registry/tc0147_registry_root_too_long.json: error: registry root is too long (2048 bytes, limit 2047 bytes)"
    }
    @{
        Name        = "registry/tc0148_update_lock_target_too_long"
        SkipCompiler = "l2_stage3"
        Args        = @("--manifest", "tests/registry/fetch.toml", "--update-lock", $tooLongLockPath)
        ExpectError = "--update-lock: error: lock file path is too long (2048 bytes, limit 2047 bytes)"
    }
    @{
        Name        = "registry/registry_requires_arg"
        Args        = @("--registry")
        ExpectError = "error: --registry requires <dir>"
    }
    @{
        Name        = "registry/fetch_requires_manifest"
        Args        = @("--fetch")
        ExpectError = "error: --fetch requires --manifest <file>"
    }
)

$cliResults = @()
foreach ($c in $cliCases) {
    if ($c.ContainsKey("SkipCompiler") -and $c.SkipCompiler -and $Compiler -match $c.SkipCompiler) {
        Write-Host "  [SKIP] $($c.Name) (compiler skipped: $($c.SkipCompiler))" -ForegroundColor DarkGray
        continue
    }
    # 幂等/命中缓存用例需要可控起点：每个用例前清掉 .matum
    Clear-Cache

    $savedEnv = @{}
    if ($c.ContainsKey("Env") -and $c.Env) {
        foreach ($k in $c.Env.Keys) {
            $savedEnv[$k] = [Environment]::GetEnvironmentVariable($k, "Process")
            [Environment]::SetEnvironmentVariable($k, [string]$c.Env[$k], "Process")
        }
    }

    $runs = 1
    if ($c.ContainsKey("RunTwice") -and $c.RunTwice) { $runs = 2 }

    $pass = $true
    $actual = ""
    $expect = ""
    $exit = -1
    $sw = [System.Diagnostics.Stopwatch]::StartNew()

    for ($runIdx = 1; $runIdx -le $runs; $runIdx++) {
        $raw = & $Compiler @($c.Args) 2>&1
        $exit = $LASTEXITCODE
        $actual = (($raw | Out-String) -replace "`r`n", "`n").Trim()

        if ($c.ContainsKey("ExpectError")) {
            $expect = $c.ExpectError
            $pass = ($exit -ne 0 -and $actual.Contains($expect))
        } else {
            if ($runIdx -eq 1) {
                $expect = ($c.ExpectOutput -replace '`n', "`n").Trim()
            } else {
                $expect = ($c.SecondExpectOutput -replace '`n', "`n").Trim()
            }
            $pass = ($exit -eq 0 -and $actual -eq $expect)
        }
        if (-not $pass) { break }
    }

    $sw.Stop()

    foreach ($k in $savedEnv.Keys) {
        [Environment]::SetEnvironmentVariable($k, $savedEnv[$k], "Process")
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
