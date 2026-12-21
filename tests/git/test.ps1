# tests/git/test.ps1 — git: 依赖获取编排（TC-0036）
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

# 本套件依赖外部 git 进程：机器上没有 git 时整体跳过（跳过不等于回归）。
$gitExe = $null
$gitCmd = Get-Command git -ErrorAction SilentlyContinue
if ($gitCmd) { $gitExe = $gitCmd.Source }
if (-not $gitExe) {
    Write-Host "  [skip] git suite: git not found on PATH" -ForegroundColor DarkGray
    return @{ Passed = 0; Failed = 0; Total = 0; Results = @() }
}

# --- 动态夹具：临时仓库 + 清单 + 锁，全部落在隔离工作目录（不入版本库） ---
# 清单必须是 https://（ADR-0020 D1），实际取货经 insteadOf 重定向到本地仓库。
$Work  = New-TestWorkDir -RootDir $RootDir -Category "git"
$Repo  = Join-Path $Work "repo.git"
$Url   = "https://test.local/repo.git"
$utf8  = New-Object System.Text.UTF8Encoding($false)

# 源树内容固定为 LF（无 BOM）。`.git/` 被 checksum_tree 排除、天然不参与摘要。
# BUG-021：同一进程内多次运行本套件（如 verify.ps1 -Bootstrap 的 L2 复验）时
# New-TestWorkDir 返回同一目录，先清掉上次的仓库夹具，保证 git init/commit 幂等。
if (Test-Path -LiteralPath $Repo) {
    Remove-Item -LiteralPath $Repo -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $Repo | Out-Null
[System.IO.File]::WriteAllText((Join-Path $Repo "lib.mtm"), "module lib`nvalue = 42`n", $utf8)
New-Item -ItemType Directory -Force -Path (Join-Path $Repo "src") | Out-Null
[System.IO.File]::WriteAllText((Join-Path $Repo "src\nested.mtm"), "module nested`nvalue = 7`n", $utf8)

& $gitExe -C $Repo init -q
if ($LASTEXITCODE -ne 0) { throw "git init failed (exit=$LASTEXITCODE)" }
& $gitExe -C $Repo config user.name  "matum test"
& $gitExe -C $Repo config user.email "matum@example.invalid"
& $gitExe -C $Repo config commit.gpgsign false
& $gitExe -C $Repo add -A
if ($LASTEXITCODE -ne 0) { throw "git add failed (exit=$LASTEXITCODE)" }
# 固定作者/提交时间，让 commit 哈希在干净环境下可复现。
$env:GIT_AUTHOR_DATE    = "2024-01-01T00:00:00+00:00"
$env:GIT_COMMITTER_DATE = "2024-01-01T00:00:00+00:00"
& $gitExe -C $Repo -c commit.gpgsign=false commit -q -m "fixture"
$commitExit = $LASTEXITCODE
$env:GIT_AUTHOR_DATE    = $null
$env:GIT_COMMITTER_DATE = $null
if ($commitExit -ne 0) { throw "git commit failed (exit=$commitExit)" }

$commit = (& $gitExe -C $Repo rev-parse HEAD).Trim()
if ($LASTEXITCODE -ne 0 -or $commit.Length -ne 40) { throw "git rev-parse HEAD failed: '$commit'" }
$short  = $commit.Substring(0, 7)

# 期望摘要 = 对源仓库复算（与取货后的工作树同构：同样的相对路径 + 内容，`.git` 均被排除）。
$sum = (& $Compiler --checksum $Repo).Trim()

# 缓存键：git- + sha256("git:<url>\n<40 位 commit>") 前 16 位小写 hex（见 fetch.c fetch_one_git）。
$sha = [System.Security.Cryptography.SHA256]::Create()
$key = "git-" + (-join ($sha.ComputeHash([System.Text.Encoding]::UTF8.GetBytes("git:$Url`n$commit")) |
    ForEach-Object { $_.ToString("x2") })).Substring(0, 16)
$cache = ".matum/deps/$key"

# file:// 重定向基址：清单里只能写 https://，取货时重写到本地仓库。
$workFwd = $Work.Replace('\', '/')
if ($workFwd -match '^([a-z]):') { $workFwd = $Matches[1].ToUpper() + $workFwd.Substring(1) }
$fileBase = "file:///$workFwd"

# 写动态清单（dependencies 固定在第 6 行，与 fetch/registry 套件同一头部口径）。
$manifestFull  = Join-Path $Work "clone.toml"
$manifestShort = Join-Path $Work "short.toml"
$lockOk        = Join-Path $Work "lock_ok.lock"
$lockMissing   = Join-Path $Work "lock_missing.lock"
$lockBad       = Join-Path $Work "lock_bad.lock"

$header = (@(
  '# git fixture',
  '[package]',
  'name = "app"',
  'id = "test.app"',
  'version = "0.1.0"',
  'dependencies = { g = "git:https://test.local/repo.git#REV" }'
) -join "`n") + "`n"
[System.IO.File]::WriteAllText($manifestFull,  ($header -replace 'REV', $commit), $utf8)
[System.IO.File]::WriteAllText($manifestShort, ($header -replace 'REV', $short),  $utf8)

$zeroSum = "sha256:0000000000000000000000000000000000000000000000000000000000000000"
[System.IO.File]::WriteAllText($lockOk, @"
version = 1

[[package]]
name = "test.repo"
version = "1.0.0"
source = "git:$Url#$commit"
checksum = "$sum"
"@, $utf8)
[System.IO.File]::WriteAllText($lockMissing, @"
version = 1

[[package]]
name = "other.lib"
version = "0.1.0"
source = "registry:other.lib"
checksum = "$zeroSum"
"@, $utf8)
[System.IO.File]::WriteAllText($lockBad, @"
version = 1

[[package]]
name = "test.repo"
version = "1.0.0"
source = "git:$Url#$commit"
checksum = "$zeroSum"
"@, $utf8)

# 缓存根 = <manifest 所在目录>/.matum（本套件清单都在 $Work 下）。
$cacheRoot = Join-Path $Work ".matum"
function Clear-Cache {
    if (Test-Path -LiteralPath $cacheRoot) {
        Remove-Item -LiteralPath $cacheRoot -Recurse -Force -ErrorAction SilentlyContinue
    }
}

# insteadOf 重定向是所有用例的公共环境：matumc 内部的 git 子进程继承它。
function Set-RedirectEnv {
    $env:GIT_CONFIG_COUNT    = "1"
    $env:GIT_CONFIG_KEY_0    = "url.$fileBase.insteadOf"
    $env:GIT_CONFIG_VALUE_0  = "https://test.local"
}
function Clear-RedirectEnv {
    Remove-Item Env:GIT_CONFIG_COUNT   -ErrorAction SilentlyContinue
    Remove-Item Env:GIT_CONFIG_KEY_0   -ErrorAction SilentlyContinue
    Remove-Item Env:GIT_CONFIG_VALUE_0 -ErrorAction SilentlyContinue
}

$result = @{ Passed = 0; Failed = 0; Total = 0; Results = @() }

$cliCases = @(
    @{
        Name         = "git/clone"
        Args         = @("--manifest", $manifestFull, "--fetch")
        ExpectOutput = "fetched=g source=git:$Url version=$commit checksum=$sum cache=$cache lock=none"
    }
    @{
        # 同参数跑两次：第二次命中缓存，前缀 cached=（幂等，不重复克隆）。
        Name          = "git/cached"
        Args          = @("--manifest", $manifestFull, "--fetch")
        RunTwice      = $true
        ExpectOutput  = "fetched=g source=git:$Url version=$commit checksum=$sum cache=$cache lock=none"
        SecondExpectOutput = "cached=g source=git:$Url version=$commit checksum=$sum cache=$cache lock=none"
    }
    @{
        Name         = "git/lock_ok"
        Args         = @("--manifest", $manifestFull, "--fetch", "--lock", $lockOk)
        ExpectOutput = "fetched=g source=git:$Url version=$commit checksum=$sum cache=$cache lock=ok"
    }
    @{
        # 锁里没有该 git 条目：打印并放行，不写锁（ADR-0020 D3 第 3 条）。
        Name         = "git/lock_missing"
        Args         = @("--manifest", $manifestFull, "--fetch", "--lock", $lockMissing)
        ExpectOutput = "fetched=g source=git:$Url version=$commit checksum=$sum cache=$cache lock=missing"
    }
    @{
        Name         = "git/checksum_mismatch"
        Args         = @("--manifest", $manifestFull, "--fetch", "--lock", $lockBad)
        ExpectError  = "checksum mismatch for 'git:$Url': expected '$zeroSum', got '$sum'"
    }
    @{
        # 短 rev（7 位 hex）且无锁：先克隆到 scratch 再 rev-parse 解析为 40 位 commit。
        Name         = "git/short_rev"
        Args         = @("--manifest", $manifestShort, "--fetch")
        ExpectOutput = "fetched=g source=git:$Url version=$commit checksum=$sum cache=$cache lock=none"
    }
    @{
        # 经环境变量注入 core.autocrlf=true：matumc 的 `-c core.autocrlf=false`
        # 必须压过它，否则 checkout 把 LF 转 CRLF、摘要随之改变。
        Name         = "git/core_config_override"
        Args         = @("--manifest", $manifestFull, "--fetch")
        Env          = @{
            GIT_CONFIG_COUNT   = "2"
            GIT_CONFIG_KEY_1   = "core.autocrlf"
            GIT_CONFIG_VALUE_1 = "true"
        }
        ExpectOutput = "fetched=g source=git:$Url version=$commit checksum=$sum cache=$cache lock=none"
    }
    @{
        # MATUM_GIT 指向不存在的可执行文件：启动失败，报 git is not available。
        Name         = "git/matum_git_missing"
        Args         = @("--manifest", $manifestFull, "--fetch")
        Env          = @{ MATUM_GIT = "C:\nonexistent\git-missing.exe" }
        ExpectError  = "git is not available"
    }
)

foreach ($c in $cliCases) {
    Clear-Cache
    Set-RedirectEnv

    # 用例级额外环境（叠加在重定向之上，跑完还原）。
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
            if ($runIdx -eq 1) { $expect = $c.ExpectOutput } else { $expect = $c.SecondExpectOutput }
            $pass = ($exit -eq 0 -and $actual -eq $expect)
        }
        if (-not $pass) { break }
    }
    $sw.Stop()

    foreach ($k in $savedEnv.Keys) {
        [Environment]::SetEnvironmentVariable($k, $savedEnv[$k], "Process")
    }
    Clear-RedirectEnv

    if ($pass) { $result.Passed++ } else { $result.Failed++ }
    $result.Total++

    $result.Results += @{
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

return $result
