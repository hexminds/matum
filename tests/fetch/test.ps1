# tests/fetch/test.ps1 — path: 依赖获取编排（TC-0034 / T-16 ①f）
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

# --- 错误路径：共享 runner 的 compile_error 断言（stderr 诊断匹配，字面量子串）
# 素材行号固定：dependencies 在第 6 行（见 tests/fetch/*.toml 的统一头部）。
$TestCases = @(
    @{
        Name     = "fetch/missing_dir"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/fetch/missing_dir.toml", "--fetch")
        ExpectErrors = "missing_dir.toml:6: error: dependency 'm': path '../checksum/nope' is not a directory"
    }
    @{
        # 存在但是文件：与「不存在」合并为同一个判定（checksum_is_dir）
        Name     = "fetch/not_a_dir"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/fetch/not_a_dir.toml", "--fetch")
        ExpectErrors = "not_a_dir.toml:6: error: dependency 'm': path '../checksum/tree/a.mtm' is not a directory"
    }
    @{
        Name     = "fetch/checksum_mismatch"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/fetch/checksum_mismatch.toml", "--fetch", "--lock", "tests/fetch/checksum_mismatch.lock")
        ExpectErrors = "checksum_mismatch.toml:6: error: checksum mismatch for 'local:../checksum/tree': expected 'sha256:0000000000000000000000000000000000000000000000000000000000000000', got 'sha256:c171ba76024282fb95a736e3bb3ade9c2b3a89da16865e67c6987ceed6a3af60'"
    }
    @{
        # TC-0035 起 registry: 已实现：无 --registry/MATUM_REGISTRY/配置时用默认根
        # <manifest 目录>/registry，本 fixture 不提供该镜像 → does not exist。
        Name     = "fetch/registry_missing_dir"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/fetch/registry.toml", "--fetch")
        ExpectErrors = "registry.toml:6: error: dependency 'r': registry source 'acme.json/1.2.3' does not exist"
    }
    @{
        # TC-0036 起 git: 已实现：无 rev 且无锁 → 无法解析 commit（离线判定，
        # 不触发外部 git）。实测克隆/缓存幂等/锁比对由 tests/git 套件覆盖。
        Name     = "fetch/git_no_lock"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/fetch/git.toml", "--fetch")
        ExpectErrors = "git.toml:6: error: dependency 'g': cannot resolve git revision without a lock entry for 'git:https://example.com/a.git'"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Fetch"

# --- 正常路径 + CLI 契约：被测对象是编译器自身的 stdout，故在本套件内断言
# （与 tests/depspec、tests/lockfile、tests/depverify 同法；runner 的 run 型断言的是产物程序输出）。
$treeSum = "sha256:c171ba76024282fb95a736e3bb3ade9c2b3a89da16865e67c6987ceed6a3af60"
$singleSum = "sha256:a753b67c2b5c618c87fb544fcca325ccc77777132626e3f3214223c23123ac69"

$cliCases = @(
    @{
        # path 依赖不进缓存、不带版本：version=- 与 cache=- 是 ADR-0020 D1 的显式声明
        Name         = "fetch/path"
        Args         = @("--manifest", "tests/fetch/path.toml", "--fetch")
        ExpectOutput = "fetched=m source=local:../checksum/tree version=- checksum=$treeSum cache=- lock=none"
    }
    @{
        # 输出顺序 = 清单声明顺序（不排序）
        Name         = "fetch/two_deps"
        Args         = @("--manifest", "tests/fetch/two_deps.toml", "--fetch")
        ExpectOutput = "fetched=m source=local:../checksum/tree version=- checksum=$treeSum cache=- lock=none`nfetched=s source=local:../checksum/single version=- checksum=$singleSum cache=- lock=none"
    }
    @{
        Name         = "fetch/lock_ok"
        Args         = @("--manifest", "tests/fetch/lock_ok.toml", "--fetch", "--lock", "tests/fetch/lock_ok.lock")
        ExpectOutput = "fetched=m source=local:../checksum/tree version=- checksum=$treeSum cache=- lock=ok"
    }
    @{
        # 锁里没有该条目：打印并放行，不写锁（ADR-0020 D3 第 3 条）
        Name         = "fetch/lock_missing"
        Args         = @("--manifest", "tests/fetch/lock_missing.toml", "--fetch", "--lock", "tests/fetch/lock_missing.lock")
        ExpectOutput = "fetched=m source=local:../checksum/tree version=- checksum=$treeSum cache=- lock=missing"
    }
    @{
        Name          = "fetch/requires_manifest"
        Args          = @("--fetch")
        ExpectError   = "error: --fetch requires --manifest <file>"
    }
)

$cliResults = @()
foreach ($c in $cliCases) {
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
