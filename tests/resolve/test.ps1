# tests/resolve/test.ps1 — 依赖求解器 + --resolve 只读输出（TC-0137 / ADR-0042 D3–D7）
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

# --resolve / --registry 求解属 C11 编译驱动层（TC-0137，ADR-0042 C6 规定自举前端不参与、
# 任务卡禁止改动 compiler/src/*.mtm）。自举前端 l2_stage3 尚无 --resolve 选项，整套件跳过。
if ($Compiler -match 'l2_stage3') {
    Write-Host "  [SKIP] resolve 套件：--resolve 为 C11 编译驱动层能力（ADR-0042 C6），自举前端 l2_stage3 不参与。" -ForegroundColor DarkGray
    return @{ Passed = 0; Failed = 0; Total = 0; Results = @() }
}

# 本套件独立复算的源树摘要（见 ADR-0019 D3 口径；每个 <ver>/ 目录仅一个 a.txt）
$sum123    = "sha256:e91e03f23dc5b70cecec5537ceadee20f6c7c04dd8281697084ce88b67eb8db6"
$sum190    = "sha256:17fc5f28c3bb907872446f0e5d51f42229b5322411d4439a4bf6de174d435501"
$sumPre129 = "sha256:116338e8e7a51c388c6b8047427f218a290245a7b0fe865e1b28aa660a89daf6"

# TC-0138 闭包夹具的源树摘要（ADR-0019 D3 口径独立复算，与实现无关）：
# 每个闭包包目录只有一个 matum.toml；acme.json/1.2.9 为同层汇合用例的选定版本。
$sum129    = "sha256:20c6ad8090280ae9b42ff9c54aaea0a583a8c189541e0b6f009cf50cd6448001"
$sumApp    = "sha256:6e8facf3207f41cda6e2a91453ec81ff64cd79e22d9da305e1fbcd9962b9ac52"
$sumApp2   = "sha256:c5354db76f0f928520aaa67d008657b6c1b2f59b0e9558cebf8aecd59c896287"
$sumLibPath = "sha256:f25625c7aac2e0452cd7d15e9dca021738451857c1596ce55a1e40317b416dfa"

$reg = "tests/resolve/registry"

# BUG-046 / TC-0145：308 字节锁版本（> 旧 CL_VER_MAX=128）必须完整回显；超过 1023 字节走诊断。
$longLockVer = "1.0.0-0a" + ("0" * 300)

# TC-0146 同源截断点夹具参数（与 tests/resolve/tc0146_* 夹具一致）：
#   $tc146LongId   = 255 字节合法 package id（< CL_ID_MAX，锁/清单均可承载）
#   $tc146LongVer  = 1023 字节合法 SemVer（< CL_VER_MAX）
#   $tc146RegRoot  = 810 字节 registry 根；三者拼出 2090 字节包路径（> CL_PATH_MAX-1 = 2047）
#   $tc146ManifestId = 305 字节清单 id（> CL_ID_MAX-1 = 255）
$tc146LongId     = "a." + ("b" * 253)
$tc146LongVer    = "1.0.0-0a" + ("0" * 1015)
$tc146RegRoot    = "r" * 810
$tc146ManifestId = "acme." + ("a" * 300)

# --- 错误路径：共享 runner 的 compile_error 断言（stderr 诊断字面量子串匹配）
# 素材行号固定：dependencies 在第 5 行（见 tests/resolve/*.toml 的统一头部）。
$TestCases = @(
    @{
        Name     = "resolve/star_no_lock"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/star_no_lock.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/star_no_lock.toml:5: error: cannot resolve version '*' without a lock entry for 'acme.json'"
    }
    @{
        Name     = "resolve/conflict"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/conflict.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/conflict.toml:5: error: no candidate version for 'acme.json' satisfies '^3.0.0'"
    }
    @{
        Name     = "resolve/group_conflict"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/group_conflict.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/group_conflict.toml:5: error: version conflict for 'acme.json': constraints [^1.2.3, ^2.0.0] have no common candidate"
    }
    @{
        Name     = "resolve/lock_stale"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/lock_stale.toml", "--resolve", "--registry", $reg, "--lock", "tests/resolve/lock_stale.lock")
        ExpectErrors = "tests/resolve/lock_stale.toml:5: error: locked version '2.0.0' for 'acme.json' does not satisfy constraint '^1.2.3'"
    }
    @{
        Name     = "resolve/no_published"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/no_published.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/no_published.toml:5: error: no published version found for 'acme.none'"
    }
    # --- TC-0138 闭包用例（ADR-0043 D2/D4/D5/D6/D8）
    @{
        Name     = "resolve/closure_circular"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/closure_cycle_root.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/registry/acme.cycb/1.0.0/matum.toml:5: error: circular dependency detected: acme.cyca -> acme.cycb -> acme.cyca"
    }
    @{
        Name     = "resolve/closure_id_mismatch"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/closure_wrongid_root.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/registry/acme.wrongid/1.0.0/matum.toml:3: error: referenced package id 'acme.wrongid' does not match manifest id 'acme.other' (tests/resolve/registry/acme.wrongid/1.0.0/matum.toml:3)"
    }
    @{
        Name     = "resolve/closure_version_mismatch"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/closure_badver_root.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/registry/acme.badver/1.0.0/matum.toml:4: error: manifest version '9.9.9' does not match resolved version '1.0.0' for 'acme.badver' (tests/resolve/registry/acme.badver/1.0.0/matum.toml:4)"
    }
    @{
        Name     = "resolve/closure_multi_source"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/closure_multisource_root.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/closure_multisource_root.toml:5: error: package 'acme.lib' is resolved from multiple sources: 'local:closure/lib' vs 'registry:acme.lib'"
    }
    @{
        Name     = "resolve/closure_cross_layer_conflict"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/closure_conflict_root.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/registry/acme.conflict/1.0.0/matum.toml:5: error: version conflict for 'acme.json': constraints [1.9.0, ^2.0.0] have no common candidate`ntests/resolve/registry/acme.conflict/1.0.0/matum.toml:5: error: required by json (tests/resolve/closure_conflict_root.toml:5), acme.conflict (tests/resolve/registry/acme.conflict/1.0.0/matum.toml:5)"
    }
    # --- SL-03 / TC-0142：ADR-0042 D8 候选清单诊断（追加在原诊断末尾，不改既有断言） ---
    @{
        Name     = "resolve/sl03_no_candidate_lists_candidates"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/conflict.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/conflict.toml:5: error: no candidate version for 'acme.json' satisfies '^3.0.0'; candidates: [1.2.3, 1.2.9, 1.3.0-alpha, 1.9.0, 2.0.0]"
    }
    @{
        Name     = "resolve/sl03_version_conflict_lists_candidates"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/group_conflict.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/group_conflict.toml:5: error: version conflict for 'acme.json': constraints [^1.2.3, ^2.0.0] have no common candidate; candidates: [1.2.3, 1.2.9, 1.3.0-alpha, 1.9.0, 2.0.0]"
    }
    @{
        Name     = "resolve/sl03_no_published_lists_visible"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/sl03_no_published.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/sl03_no_published.toml:5: error: no published version found for 'acme.nopub'; visible entries: [latest, tmp]"
    }
    # --- SL-05 / TC-0143：重复 source 锁在 --resolve 与 --verify-lock 均明确报错 ---
    @{
        Name     = "resolve/sl05_dup_source_resolve"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/sl05_dup_source.toml", "--resolve", "--registry", $reg, "--lock", "tests/resolve/sl05_dup_source.lock")
        ExpectErrors = "two lock entries share source 'registry:acme.json'"
    }
    @{
        Name     = "resolve/sl05_dup_source_verify"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/sl05_dup_source.toml", "--verify-lock", "tests/resolve/sl05_dup_source.lock", "--registry", $reg)
        ExpectErrors = "sl05_dup_source.lock:9: error: two lock entries share source 'registry:acme.json'"
    }
    # SL-10 / TC-0144：上界为 300 位纯数字标识时，1.0.0-2/9/10 按数值均小于上界，
    # 旧实现按整串 strcmp 会把 2/9 判成大于上界并误选 1.0.0-9。
    @{
        Name     = "resolve/sl10_long_prerelease_reject"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/sl10_long_prerelease.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/sl10_long_prerelease.toml:5: error: no candidate version for 'acme.preord4' satisfies '>=1.0.0-100"
    }
    # --- BUG-046 / TC-0145：超长版本不得静默截断；超过缓冲上限必须诊断 ---
    @{
        Name     = "resolve/bug046_overlong_lock_version"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/bug046_overlong_lock_version.toml", "--resolve", "--registry", $reg, "--lock", "tests/resolve/bug046_overlong_lock_version.lock")
        ExpectErrors = "tests/resolve/bug046_overlong_lock_version.toml:5: error: version string for 'acme.json' is too long (1108 bytes, limit 1023 bytes)"
    }
    @{
        Name     = "resolve/bug046_long_manifest_version"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/bug046_long_manifest_root.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/bug046_longver_pkg/matum.toml:4: error: version string for 'acme.longver' is too long (1108 bytes, limit 1023 bytes)"
    }
    # --- TC-0146：同源截断点——超长标识/清单 id/包路径必须诊断，不得静默截断 ---
    @{
        Name     = "resolve/tc0146_path_too_long"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/tc0146_path_too_long.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/tc0146_path_too_long.toml:5: error: dependency path for 'lib' is too long (300 bytes, limit 255 bytes)"
    }
    @{
        Name     = "resolve/tc0146_git_url_too_long"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/tc0146_git_url_too_long.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/tc0146_git_url_too_long.toml:5: error: git url for 'lib' is too long (308 bytes, limit 255 bytes)"
    }
    @{
        Name     = "resolve/tc0146_manifest_id_too_long"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/tc0146_manifest_id_too_long.toml", "--resolve", "--registry", $reg)
        ExpectErrors = "tests/resolve/tc0146_longid_pkg/matum.toml:3: error: package id for 'lib' is too long (305 bytes, limit 255 bytes)"
    }
    @{
        Name     = "resolve/tc0146_package_path_too_long"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/resolve/tc0146_package_path_too_long.toml", "--resolve", "--registry", $tc146RegRoot, "--lock", "tests/resolve/tc0146_package_path_too_long.lock")
        ExpectErrors = "tests/resolve/tc0146_package_path_too_long.toml:5: error: package path for '$tc146LongId' is too long (2090 bytes, limit 2047 bytes)"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Resolve"

# --- 正常路径 + CLI 契约：被测对象是编译器自身的 stdout，故在本套件内断言
# （与 tests/fetch、tests/registry、tests/depverify 同法）。

$cliCases = @(
    @{
        Name         = "resolve/lock_priority"
        Args         = @("--manifest", "tests/resolve/lock_priority.toml", "--resolve", "--registry", $reg, "--lock", "tests/resolve/lock_priority.lock")
        ExpectOutput = "resolved=json id=acme.json version=1.2.3 source=registry:acme.json checksum=$sum123`nresolved=1"
    }
    @{
        Name         = "resolve/star_locked"
        Args         = @("--manifest", "tests/resolve/star_locked.toml", "--resolve", "--registry", $reg, "--lock", "tests/resolve/star_locked.lock")
        ExpectOutput = "resolved=json id=acme.json version=1.2.3 source=registry:acme.json checksum=$sum123`nresolved=1"
    }
    @{
        Name         = "resolve/caret_highest"
        Args         = @("--manifest", "tests/resolve/caret_highest.toml", "--resolve", "--registry", $reg)
        ExpectOutput = "resolved=json id=acme.json version=1.9.0 source=registry:acme.json checksum=$sum190`nresolved=1"
    }
    @{
        Name         = "resolve/prerelease_not_selected"
        Args         = @("--manifest", "tests/resolve/prerelease.toml", "--resolve", "--registry", $reg)
        ExpectOutput = "resolved=json id=acme.pre version=1.2.9 source=registry:acme.pre checksum=$sumPre129`nresolved=1"
    }
    @{
        Name         = "resolve/ignores_non_version_dirs"
        Args         = @("--manifest", "tests/resolve/ignores_non_version.toml", "--resolve", "--registry", $reg)
        ExpectOutput = "resolved=json id=acme.json version=1.9.0 source=registry:acme.json checksum=$sum190`nresolved=1"
    }
    @{
        Name         = "resolve/deterministic_order"
        Args         = @("--manifest", "tests/resolve/caret_highest.toml", "--resolve", "--registry", $reg)
        ExpectOutput = "resolved=json id=acme.json version=1.9.0 source=registry:acme.json checksum=$sum190`nresolved=1"
        AssertSameTwice = $true
    }
    @{
        Name        = "resolve/requires_manifest"
        Args        = @("--resolve")
        ExpectError = "error: --resolve requires --manifest <file>"
    }
    # --- TC-0138 闭包正例（ADR-0043 D1/D3/D7）
    @{
        Name         = "resolve/closure_transitive"
        Args         = @("--manifest", "tests/resolve/closure_root.toml", "--resolve", "--registry", $reg)
        ExpectOutput = "resolved=app id=acme.app version=1.0.0 source=registry:acme.app checksum=$sumApp`nresolved=acme.app id=acme.json version=1.9.0 source=registry:acme.json checksum=$sum190`nresolved=2"
    }
    @{
        Name         = "resolve/closure_path_manifest"
        Args         = @("--manifest", "tests/resolve/closure_path_root.toml", "--resolve", "--registry", $reg)
        ExpectOutput = "resolved=lib id=acme.lib version=2.0.0 source=local:closure/lib checksum=$sumLibPath`nresolved=acme.lib id=acme.json version=1.9.0 source=registry:acme.json checksum=$sum190`nresolved=2"
    }
    @{
        Name         = "resolve/closure_same_layer_merge"
        Args         = @("--manifest", "tests/resolve/closure_merge_root.toml", "--resolve", "--registry", $reg)
        ExpectOutput = "resolved=p1 id=acme.app version=1.0.0 source=registry:acme.app checksum=$sumApp`nresolved=p2 id=acme.app2 version=1.0.0 source=registry:acme.app2 checksum=$sumApp2`nresolved=acme.app id=acme.json version=1.2.9 source=registry:acme.json checksum=$sum129`nresolved=3"
    }
    # --- SL-01 / TC-0142：预发布混合段判定与字母段高于纯数字段 ---
    @{
        Name         = "resolve/sl01_diff_digit_alnum"
        Args         = @("--manifest", "tests/resolve/sl01_diff_digit_alnum.toml", "--resolve", "--registry", $reg)
        ExpectOutput = "resolved=json id=acme.preord version=1.0.0-2a source=registry:acme.preord checksum=sha256:e1471b77bb5ff66c27f9349e2ba97827605ed7aa001a7e2a60a92bc118b49820`nresolved=1"
    }
    @{
        Name         = "resolve/sl01_leading_zero_ident"
        Args         = @("--manifest", "tests/resolve/sl01_leading_zero_ident.toml", "--resolve", "--registry", $reg)
        ExpectOutput = "resolved=json id=acme.preord2 version=1.0.0-01a source=registry:acme.preord2 checksum=sha256:0e4d30b0ace8acbc8db3591cff1a87d17a770d0d78e519b67fcca1eb1c6035cf`nresolved=1"
    }
    @{
        Name         = "resolve/sl01_alpha_after_num"
        Args         = @("--manifest", "tests/resolve/sl01_alpha_after_num.toml", "--resolve", "--registry", $reg)
        ExpectOutput = "resolved=json id=acme.preord3 version=1.0.0-alpha source=registry:acme.preord3 checksum=sha256:eab685e8d8bb3024e9a6f31dac09e9e326d5836bc80ff090d95b40c1c0f88b4b`nresolved=1"
    }
    # --- SL-10 / TC-0144：上界为 300 位纯数字标识，<= 应接受全部三个纯数字候选并取数值最高者 ---
    @{
        Name         = "resolve/sl10_long_prerelease_accept"
        Args         = @("--manifest", "tests/resolve/sl10_long_prerelease_accept.toml", "--resolve", "--registry", $reg)
        ExpectOutput = "resolved=json id=acme.preord4 version=1.0.0-10 source=registry:acme.preord4 checksum=sha256:cf7abc51eae2453a9aeec34a21c9f4315975fd1a6e04d4fff4a01a9df42ec691`nresolved=1"
    }
    # --- BUG-046 / TC-0145：308 字节锁版本经 --resolve --lock 必须逐字节完整回显 ---
    @{
        Name         = "resolve/bug046_long_lock_version"
        Args         = @("--manifest", "tests/resolve/bug046_long_lock_version.toml", "--resolve", "--registry", $reg, "--lock", "tests/resolve/bug046_long_lock_version.lock")
        ExpectOutput = "resolved=json id=acme.json version=$longLockVer source=registry:acme.json checksum=sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef`nresolved=1"
    }
)

$cliResults = @()
foreach ($c in $cliCases) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()

    $runs = 1
    if ($c.ContainsKey("AssertSameTwice") -and $c.AssertSameTwice) { $runs = 2 }

    $pass = $true
    $actual = ""
    $expect = ""
    $exit = -1
    $firstOut = $null

    for ($runIdx = 1; $runIdx -le $runs; $runIdx++) {
        $raw = & $Compiler @($c.Args) 2>&1
        $exit = $LASTEXITCODE
        $actual = (($raw | Out-String) -replace "`r`n", "`n").Trim()

        if ($c.ContainsKey("ExpectError")) {
            $expect = $c.ExpectError
            $pass = ($exit -ne 0 -and $actual.Contains($expect))
        } else {
            $expect = ($c.ExpectOutput -replace '`n', "`n").Trim()
            $pass = ($exit -eq 0 -and $actual -eq $expect)
        }
        if ($runIdx -eq 1) { $firstOut = $actual }
        elseif ($actual -ne $firstOut) {
            # 确定性：两次运行输出必须逐字节一致（候选排序稳定）
            $pass = $false
            $expect = "(two runs byte-identical) $($c.ExpectOutput -replace '`n', "`n")"
        }
        if (-not $pass) { break }
    }

    $sw.Stop()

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

# --- resolve/closure_git_manifest：git: 依赖的清单只在「已获取/已缓存的工作树」里可读
# （ADR-0043 D1）。--resolve 只读不获取，故这里按 ADR-0020 D2 的缓存键布局在临时目录里
# 造出 <base>/.matum/deps/git-<key>/matum.toml（key = git- + sha256("git:<url>\n<commit>") 前 16 位）。
$gitSw = [System.Diagnostics.Stopwatch]::StartNew()
$gitWork = Join-Path $result.WorkDir "gitcase"
$gitPkgDir = Join-Path $gitWork ".matum\deps\git-039041450758398f"
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
$lf = [char]10
New-Item -ItemType Directory -Force -Path $gitPkgDir | Out-Null
$gitRootManifest = @("[package]", 'name = "app"', 'id = "demo.app"', 'version = "0.1.0"', 'dependencies = { g = "git:https://example.com/g.git#0123456789abcdef0123456789abcdef01234567" }') -join $lf
$gitPkgManifest = @("[package]", 'name = "gitpkg"', 'id = "acme.gitpkg"', 'version = "1.0.0"', 'dependencies = { json = "registry:acme.json@^1.2.3" }') -join $lf
[System.IO.File]::WriteAllText((Join-Path $gitWork "matum.toml"), $gitRootManifest, $utf8NoBom)
[System.IO.File]::WriteAllText((Join-Path $gitPkgDir "matum.toml"), $gitPkgManifest, $utf8NoBom)
$gitRaw = & $Compiler @("--manifest", (Join-Path $gitWork "matum.toml"), "--resolve", "--registry", $reg) 2>&1
$gitExit = $LASTEXITCODE
$gitActual = (($gitRaw | Out-String) -replace [char]13, "").Trim()
$gitExpect = @("resolved=g id=acme.gitpkg version=1.0.0 source=git:https://example.com/g.git checksum=-", "resolved=acme.gitpkg id=acme.json version=1.9.0 source=registry:acme.json checksum=$sum190", "resolved=2") -join $lf
$gitPass = ($gitExit -eq 0 -and $gitActual -eq $gitExpect)
$gitSw.Stop()

if ($gitPass) { $result.Passed++ } else { $result.Failed++ }
$result.Total++
$cliResults += @{
    Name           = "resolve/closure_git_manifest"
    Type           = "cli"
    Expected       = $gitExpect -replace [char]10, '\n'
    Actual         = $gitActual + " (exit=$gitExit)"
    Status         = if ($gitPass) { "PASS" } else { "FAIL" }
    Duration       = $gitSw.ElapsedMilliseconds
    Source         = ""
    CompileCommand = "$Compiler --manifest <tmp>/gitcase/matum.toml --resolve --registry $reg"
    RunCommand     = ""
    Input          = ""
    CompileOutput  = if ($gitPass) { "" } else { $gitActual }
    Tokens         = ""
    Ast            = ""
    Ir             = ""
}
$gitMark = if ($gitPass) { "PASS" } else { "FAIL" }
$gitColor = if ($gitPass) { "Green" } else { "Red" }
Write-Host "  resolve/closure_git_manifest ... $gitMark" -ForegroundColor $gitColor
if (-not $gitPass) {
    Write-Host "    expected: $gitExpect" -ForegroundColor DarkGray
    Write-Host "    actual  : $gitActual (exit=$gitExit)" -ForegroundColor DarkGray
}

# --- resolve/writes_nothing：--resolve 只打印、不写 matum.lock、不改清单（ADR-0042 D7）
$wnSw = [System.Diagnostics.Stopwatch]::StartNew()
$wnManifest = Join-Path $PSScriptRoot "caret_highest.toml"
$wnLock = Join-Path $PSScriptRoot "matum.lock"
if (Test-Path -LiteralPath $wnLock) { Remove-Item -LiteralPath $wnLock -Force }
$beforeBytes = [System.IO.File]::ReadAllBytes($wnManifest)
$wnRaw = & $Compiler @("--manifest", "tests/resolve/caret_highest.toml", "--resolve", "--registry", $reg) 2>&1
$wnExit = $LASTEXITCODE
$wnActual = (($wnRaw | Out-String) -replace "`r`n", "`n").Trim()
$afterBytes = [System.IO.File]::ReadAllBytes($wnManifest)
$wnLockCreated = Test-Path -LiteralPath $wnLock
$wnExpect = "resolved=json id=acme.json version=1.9.0 source=registry:acme.json checksum=$sum190`nresolved=1"
$wnPass = ($wnExit -eq 0 -and $wnActual -eq $wnExpect -and -not $wnLockCreated -and
           ([Convert]::ToBase64String($beforeBytes) -eq [Convert]::ToBase64String($afterBytes)))
$wnSw.Stop()

if ($wnPass) { $result.Passed++ } else { $result.Failed++ }
$result.Total++
$cliResults += @{
    Name           = "resolve/writes_nothing"
    Type           = "cli"
    Expected       = "$wnExpect`n(no matum.lock written, manifest unchanged)"
    Actual         = $wnActual + " (lock_created=$wnLockCreated exit=$wnExit)"
    Status         = if ($wnPass) { "PASS" } else { "FAIL" }
    Duration       = $wnSw.ElapsedMilliseconds
    Source         = ""
    CompileCommand = "$Compiler --manifest tests/resolve/caret_highest.toml --resolve --registry $reg"
    RunCommand     = ""
    Input          = ""
    CompileOutput  = if ($wnPass) { "" } else { $wnActual }
    Tokens         = ""
    Ast            = ""
    Ir             = ""
}
$wnMark = if ($wnPass) { "PASS" } else { "FAIL" }
$wnColor = if ($wnPass) { "Green" } else { "Red" }
Write-Host "  resolve/writes_nothing ... $wnMark" -ForegroundColor $wnColor
if (-not $wnPass) {
    Write-Host "    expected: $wnExpect (no lock written, manifest unchanged)" -ForegroundColor DarkGray
    Write-Host "    actual  : $wnActual (lock_created=$wnLockCreated exit=$wnExit)" -ForegroundColor DarkGray
}

$result.Results = @($result.Results) + $cliResults
return $result
