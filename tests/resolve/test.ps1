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

$reg = "tests/resolve/registry"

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
