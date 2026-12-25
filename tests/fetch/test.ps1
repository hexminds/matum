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

# TC-0146：registry 根 810 字节（与 tests/resolve 同构；id 255 + 版本 1023 拼出 2090 字节源路径）
$tc146RegRoot = "r" * 810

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
    @{
        # TC-0146：registry 源目录路径超 CL_PATH_MAX-1（id 255 + 版本 1023 + registry 根 810
        # = 2090 字节）时必须诊断，不得静默截断路径后按错路径判定「不存在」。
        Name     = "fetch/tc0146_registry_source_path_too_long"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        SkipCompiler = "l2_stage3"
        CompilerArgs = @("--manifest", "tests/fetch/tc0146_registry_source_path.toml", "--fetch", "--registry", $tc146RegRoot, "--lock", "tests/fetch/tc0146_registry_source_path.lock")
        ExpectErrors = "tests/fetch/tc0146_registry_source_path.toml:5: error: registry source path for 'm' is too long (2090 bytes, limit 2047 bytes)"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Fetch"

# --- 正常路径 + CLI 契约：被测对象是编译器自身的 stdout，故在本套件内断言
# （与 tests/depspec、tests/lockfile、tests/depverify 同法；runner 的 run 型断言的是产物程序输出）。
$treeSum = "sha256:c171ba76024282fb95a736e3bb3ade9c2b3a89da16865e67c6987ceed6a3af60"
$singleSum = "sha256:a753b67c2b5c618c87fb544fcca325ccc77777132626e3f3214223c23123ac69"

# 闭包获取使用临时项目，保证首次获取与缓存命中互相独立于工作区。
$closureDir = Join-Path $result.WorkDir "closure"
New-Item -ItemType Directory -Force -Path $closureDir | Out-Null
$closureManifest = Join-Path $closureDir "matum.toml"
Copy-Item -LiteralPath (Join-Path $PSScriptRoot "closure.toml") -Destination $closureManifest
$closureRegistry = Join-Path $RootDir "tests/resolve/registry"
$closureAppSum = "sha256:6e8facf3207f41cda6e2a91453ec81ff64cd79e22d9da305e1fbcd9962b9ac52"
$closureJsonSum = "sha256:17fc5f28c3bb907872446f0e5d51f42229b5322411d4439a4bf6de174d435501"
# 独立按 ADR-0019 D3 计算仅含一个文件的夹具摘要。
function Get-ClosureFixtureChecksum([string]$File) {
    $bytes = [System.IO.File]::ReadAllBytes($File)
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        $fileHash = ([BitConverter]::ToString($sha.ComputeHash($bytes))).Replace("-", "").ToLowerInvariant()
        $record = "matum.toml" + [char]0 + $bytes.Length + [char]0 + $fileHash + [char]10
        $digest = $sha.ComputeHash([System.Text.Encoding]::UTF8.GetBytes($record))
        return "sha256:" + ([BitConverter]::ToString($digest)).Replace("-", "").ToLowerInvariant()
    } finally { $sha.Dispose() }
}
$pathDir = Join-Path $result.WorkDir "closure-path"
Copy-Item -LiteralPath (Join-Path $RootDir "tests/depverify/closure") -Destination $pathDir -Recurse
$pathAppSum = Get-ClosureFixtureChecksum (Join-Path $pathDir "app/matum.toml")
$pathLeafSum = Get-ClosureFixtureChecksum (Join-Path $pathDir "leaf/matum.toml")
$cycleDir = Join-Path $result.WorkDir "closure-cycle"
New-Item -ItemType Directory -Force -Path $cycleDir | Out-Null
$cycleManifest = Join-Path $cycleDir "matum.toml"
Copy-Item -LiteralPath (Join-Path $PSScriptRoot "closure_cycle.toml") -Destination $cycleManifest
$cliCases = @(
    @{
        Name = "fetch/closure_cross_root_cycle"
        SkipCompiler = "l2_stage3"
        Args = @("--manifest", $cycleManifest, "--fetch", "--registry", $closureRegistry)
        ExpectError = "circular dependency detected: acme.cyca -> acme.cycb -> acme.cyca"
    }
    @{
        Name = "fetch/closure_path"
        SkipCompiler = "l2_stage3"
        Args = @("--manifest", (Join-Path $pathDir "matum.toml"), "--fetch")
        ExpectOutput = "fetched=app source=local:./app version=- checksum=$pathAppSum cache=- lock=none`nfetched=demo.app source=local:../leaf version=- checksum=$pathLeafSum cache=- lock=none"
        UnchangedFile = (Join-Path $pathDir "ok.lock")
    }
    @{
        Name = "fetch/closure_registry"
        SkipCompiler = "l2_stage3"
        Args = @("--manifest", $closureManifest, "--fetch", "--registry", $closureRegistry)
        ExpectOutput = "fetched=app source=registry:acme.app version=1.0.0 checksum=$closureAppSum cache=.matum/deps/registry-00b0eb7ffea2789e lock=none`nfetched=acme.app source=registry:acme.json version=1.9.0 checksum=$closureJsonSum cache=.matum/deps/registry-8d97a475ad59d105 lock=none"
    }
    @{
        Name = "fetch/closure_checksum_mismatch"
        SkipCompiler = "l2_stage3"
        Args = @("--manifest", $closureManifest, "--fetch", "--registry", $closureRegistry, "--lock", (Join-Path $RootDir "tests/fetch/closure_bad.lock"))
        ExpectError = "checksum mismatch for 'registry:acme.json': expected 'sha256:0000000000000000000000000000000000000000000000000000000000000000', got '$closureJsonSum'"
    }
    @{
        Name = "fetch/closure_cached"
        SkipCompiler = "l2_stage3"
        Args = @("--manifest", $closureManifest, "--fetch", "--registry", $closureRegistry)
        ExpectOutput = "cached=app source=registry:acme.app version=1.0.0 checksum=$closureAppSum cache=.matum/deps/registry-00b0eb7ffea2789e lock=none`ncached=acme.app source=registry:acme.json version=1.9.0 checksum=$closureJsonSum cache=.matum/deps/registry-8d97a475ad59d105 lock=none"
    }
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
    if ($c.ContainsKey("SkipCompiler") -and $Compiler -match $c.SkipCompiler) {
        Write-Host "  $($c.Name) ... [SKIP] (compiler skipped: $($c.SkipCompiler))" -ForegroundColor DarkGray
        continue
    }
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $before = $null
    if ($c.ContainsKey("UnchangedFile")) {
        $before = [Convert]::ToBase64String([System.IO.File]::ReadAllBytes($c.UnchangedFile))
    }
    $raw = & $Compiler @($c.Args) 2>&1
    $exit = $LASTEXITCODE
    $unchanged = $true
    if ($c.ContainsKey("UnchangedFile")) {
        $unchanged = (Test-Path -LiteralPath $c.UnchangedFile) -and
            ($before -eq [Convert]::ToBase64String([System.IO.File]::ReadAllBytes($c.UnchangedFile)))
    }
    $sw.Stop()

    $actual = (($raw | Out-String) -replace "`r`n", "`n").Trim()
    if ($c.ContainsKey("ExpectError")) {
        $expect = $c.ExpectError
        $pass = ($exit -ne 0 -and $actual.Contains($expect))
    } else {
        $expect = ($c.ExpectOutput -replace '`n', "`n").Trim()
        $pass = ($exit -eq 0 -and $actual -eq $expect)
    }
    $pass = $pass -and $unchanged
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
