# tests/lockwrite/test.ps1 — 锁写入与 --locked / --frozen（TC-0141 / ADR-0045 D1–D7 / ADR-0046）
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

# 锁写入属 C11 编译驱动层（ADR-0045 C6）：自举前端 l2_stage3 不参与，整套件跳过。
if ($Compiler -match 'l2_stage3') {
    Write-Host "  [SKIP] lockwrite 套件：--update-lock 为 C11 编译驱动层能力（ADR-0045 C6），自举前端 l2_stage3 不参与。" -ForegroundColor DarkGray
    return @{ Passed = 0; Failed = 0; Total = 0; Results = @() }
}

$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
$WorkDir = New-TestWorkDir -RootDir $RootDir -Category "lockwrite"
$reg = Join-Path $PSScriptRoot "registry"

# 独立复算的源树摘要（ADR-0019 D3 口径，见夹具中的固定文件内容）
$sumJson = "sha256:1518638bb4b3b34e4e6e4f1b8f4d87963903fa65982cd4436a7879b76d8f9bb3"
$sumUtil = "sha256:1b2b177f5780a24361f5fe6d5469360242c756e586ff090a6c8ce040ff466400"
$sumApp  = "sha256:be3c0be87ce419b5d94b25414d0121b89267f69cc381fe5710b02d4dd1e8d2fb"
$sumLeaf = "sha256:dc7402a459a97e6e0cf0c677a0c0b19b6403527b75db41744440747aa18dd79f"
$sumGit  = "sha256:0bafd72a255e5089ae6082ce8d2596141782b0dadf10d5aadf3a68035d5b87b0"
$commit  = "0123456789abcdef0123456789abcdef01234567"
$gitUrl  = "https://example.com/util.git"

function New-CaseDir([string]$name) {
    $dir = Join-Path $WorkDir ("case_" + $name + "_" + ([guid]::NewGuid().ToString("N").Substring(0, 8)))
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot "cases\$name") -Destination $dir -Recurse -Force
    if ($name -eq "d2") {
        # manifest 内 path:../leaf 相对 <caseDir> 解析，叶子目录需放在同层
        $sibling = Join-Path $WorkDir "leaf"
        if (-not (Test-Path -LiteralPath $sibling)) {
            Copy-Item -LiteralPath (Join-Path $PSScriptRoot "cases\d2\leaf") -Destination $sibling -Recurse -Force
        }
    }
    return $dir
}

function Invoke-Raw([string[]]$rawArgs) {
    $tag = [guid]::NewGuid().ToString("N")
    $outFile = Join-Path $WorkDir ("raw_" + $tag + ".out")
    $errFile = Join-Path $WorkDir ("raw_" + $tag + ".err")
    $proc = Start-Process -FilePath $Compiler -ArgumentList $rawArgs `
        -RedirectStandardOutput $outFile -RedirectStandardError $errFile -NoNewWindow -PassThru
    $proc.WaitForExit(60000) | Out-Null
    $out = ([System.IO.File]::ReadAllText($outFile, $utf8NoBom)) -replace "`r`n", "`n"
    $err = ([System.IO.File]::ReadAllText($errFile, $utf8NoBom)) -replace "`r`n", "`n"
    Remove-Item -LiteralPath $outFile, $errFile -Force -ErrorAction SilentlyContinue
    return @{ Exit = $proc.ExitCode; Out = $out; Err = $err }
}

function Read-Text([string]$path) {
    return [System.IO.File]::ReadAllText($path, $utf8NoBom)
}

function Write-Text([string]$path, [string]$text) {
    [System.IO.File]::WriteAllText($path, $text, $utf8NoBom)
}

function Get-TmpFiles([string]$dir) {
    return @(Get-ChildItem -LiteralPath $dir -Force -File -Filter "*.tmp-*" -ErrorAction SilentlyContinue)
}

function New-GitCache([string]$caseDir) {
    $seed = "git:$gitUrl`n$commit"
    $bytes = [System.Text.Encoding]::UTF8.GetBytes($seed)
    $sha = [System.Security.Cryptography.SHA256]::Create()
    $hex = [System.BitConverter]::ToString($sha.ComputeHash($bytes)).Replace("-", "").ToLowerInvariant()
    $cacheDir = Join-Path $caseDir (".matum\deps\git-" + $hex.Substring(0, 16))
    New-Item -ItemType Directory -Force -Path $cacheDir | Out-Null
    Write-Text (Join-Path $cacheDir "util.txt") "git source`n"
    return $cacheDir
}

# --- 标准 compile_error 用例（固定文案断言，D3 / D5 / D6 / D7） -----------------
$TestCases = @(
    @{
        Name = "lockwrite/requires_manifest"
        File = "tests/manifest/empty.mtm"
        Type = "compile_error"
        CompilerArgs = @("--update-lock")
        ExpectErrors = "error: --update-lock requires --manifest <file>"
    }
    @{
        Name = "lockwrite/d3_git_uncached"
        File = "tests/manifest/empty.mtm"
        Type = "compile_error"
        CompilerArgs = @("--manifest", "tests/lockwrite/cases/git_uncached/matum.toml",
                         "--update-lock", "--registry", $reg)
        ExpectErrors = "cannot compute checksum for 'https://example.com/util.git': run --fetch first"
    }
    @{
        Name = "lockwrite/d5_locked_missing"
        File = "tests/manifest/empty.mtm"
        Type = "compile_error"
        CompilerArgs = @("--manifest", "tests/lockwrite/cases/stale/matum.toml",
                         "--locked", "--verify-lock", "tests/lockwrite/cases/stale/absent.lock")
        ExpectErrors = "no lock file present, run --update-lock first"
    }
    @{
        Name = "lockwrite/d6_frozen_no_lock"
        File = "tests/manifest/empty.mtm"
        Type = "compile_error"
        CompilerArgs = @("--manifest", "tests/lockwrite/cases/frozen/matum.toml",
                         "--frozen", "--verify-lock", "tests/lockwrite/cases/frozen/absent.lock")
        ExpectErrors = "no lock file present, run --update-lock first"
    }
    @{
        Name = "lockwrite/d6_frozen_conflicts_update"
        File = "tests/manifest/empty.mtm"
        Type = "compile_error"
        CompilerArgs = @("--manifest", "tests/lockwrite/cases/d1/matum.toml",
                         "--frozen", "--update-lock")
        ExpectErrors = "error: --frozen cannot be combined with --update-lock"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Lockwrite"
$cliResults = @()

function Add-CustomResult([string]$name, [bool]$ok, [string]$expected, [string]$actual, [string]$cmd) {
    $script:result.Total++
    if ($ok) { $script:result.Passed++ } else { $script:result.Failed++ }
    $script:cliResults += @{
        Name           = $name
        Type           = "cli"
        Expected       = $expected
        Actual         = $actual
        Status         = if ($ok) { "PASS" } else { "FAIL" }
        Duration       = 0
        Source         = ""
        CompileCommand = $cmd
        RunCommand     = ""
        Input          = ""
        CompileOutput  = if ($ok) { "" } else { $actual }
        Tokens         = ""
        Ast            = ""
        Ir             = ""
    }
    Write-Host "  $name ... $(if ($ok) { 'PASS' } else { 'FAIL' })" -ForegroundColor $(if ($ok) { 'Green' } else { 'Red' })
    if (-not $ok) {
        Write-Host "    expected: $expected" -ForegroundColor DarkGray
        Write-Host "    actual  : $actual" -ForegroundColor DarkGray
    }
}

# --- D1 字节形态：version = 1 + 按 (name, version) 升序 + 固定键序 + 一个空行 ---
$d1 = New-CaseDir "d1"
$d1Lock = Join-Path $d1 "matum.lock"
$d1Args = @("--manifest", (Join-Path $d1 "matum.toml"), "--update-lock", "--registry", $reg)
$d1Run = Invoke-Raw $d1Args
$d1Expect = "version = 1`n`n[[package]]`nname = `"acme.json`"`nversion = `"1.2.3`"`nsource = `"registry:acme.json`"`nchecksum = `"$sumJson`"`n`n[[package]]`nname = `"beta.util`"`nversion = `"2.0.0`"`nsource = `"registry:beta.util`"`nchecksum = `"$sumUtil`"`n"
$d1Actual = if (Test-Path -LiteralPath $d1Lock) { Read-Text $d1Lock } else { "(no lock file)" }
$d1Tmps = Get-TmpFiles $d1
$d1Ok = ($d1Run.Exit -eq 0 -and $d1Run.Out.Trim() -eq "updated=2" -and
         $d1Actual -eq $d1Expect -and $d1Tmps.Count -eq 0)
Add-CustomResult "lockwrite/d1_bytes" $d1Ok $d1Expect `
    ("exit=$($d1Run.Exit) stdout=$($d1Run.Out.Trim()) err=$($d1Run.Err.Trim()) lock=[$d1Actual] tmps=$($d1Tmps.Count)") `
    ("$Compiler --manifest <tmp>/d1/matum.toml --update-lock --registry <reg>")

# --- D2 name 映射 + D3 checksum 逐包复算 + ADR-0046 叶子 round-trip --------------
$d2 = New-CaseDir "d2"
New-GitCache $d2 | Out-Null
$d2Lock = Join-Path $d2 "matum.lock"
$d2Args = @("--manifest", (Join-Path $d2 "matum.toml"), "--update-lock", "--registry", $reg)
$d2Run = Invoke-Raw $d2Args
$d2Expect = "version = 1`n`n[[package]]`nname = `"acme.json`"`nversion = `"1.2.3`"`nsource = `"registry:acme.json`"`nchecksum = `"$sumJson`"`n`n[[package]]`nname = `"demo.pkg`"`nversion = `"1.0.0`"`nsource = `"local:./app`"`nchecksum = `"$sumApp`"`n`n[[package]]`nname = `"git:$gitUrl`"`nversion = `"-`"`nsource = `"git:$gitUrl#$commit`"`nchecksum = `"$sumGit`"`n`n[[package]]`nname = `"local:../leaf`"`nversion = `"-`"`nsource = `"local:../leaf`"`nchecksum = `"$sumLeaf`"`n"
$d2Actual = if (Test-Path -LiteralPath $d2Lock) { Read-Text $d2Lock } else { "(no lock file)" }
$d2Ok = ($d2Run.Exit -eq 0 -and $d2Run.Out.Trim() -eq "updated=4" -and $d2Actual -eq $d2Expect)
Add-CustomResult "lockwrite/d2_name_mapping" $d2Ok $d2Expect `
    ("exit=$($d2Run.Exit) stdout=$($d2Run.Out.Trim()) err=$($d2Run.Err.Trim()) lock=[$d2Actual]") `
    ("$Compiler --manifest <tmp>/d2/matum.toml --update-lock --registry <reg>")

# 写出的叶子锁必须能被 --lock 与 --verify-lock 读回（ADR-0046 D5）
$rtLock = Invoke-Raw @("--lock", $d2Lock)
$rtVerify = Invoke-Raw @("--manifest", (Join-Path $d2 "matum.toml"), "--verify-lock", $d2Lock, "--registry", $reg)
$rtLockExpect = "version=1`npackage=acme.json 1.2.3 registry:acme.json $sumJson`npackage=demo.pkg 1.0.0 local:./app $sumApp`npackage=git:$gitUrl - git:$gitUrl#$commit $sumGit`npackage=local:../leaf - local:../leaf $sumLeaf"
$rtVerifyExpect = "dep=json source=registry:acme.json version=1.2.3`ndep=app source=local:./app version=-`ndep=leaf source=local:../leaf version=-`ndep=util source=git:$gitUrl version=-`nverified=4"
$rtExpect = "lock: exit=0 stdout=`"$rtLockExpect`"; verify: exit=0 stdout=`"$rtVerifyExpect`""
$rtActual = "lock: exit=$($rtLock.Exit) stdout=$($rtLock.Out.Trim()) err=$($rtLock.Err.Trim()); verify: exit=$($rtVerify.Exit) stdout=$($rtVerify.Out.Trim()) err=$($rtVerify.Err.Trim())"
$rtOk = ($rtLock.Exit -eq 0 -and $rtLock.Out.Trim() -eq $rtLockExpect -and
         $rtVerify.Exit -eq 0 -and $rtVerify.Out.Trim() -eq $rtVerifyExpect)
Add-CustomResult "lockwrite/leaf_roundtrip" $rtOk $rtExpect $rtActual `
    ("$Compiler --lock <written.lock>; $Compiler --manifest <tmp>/d2/matum.toml --verify-lock <written.lock>")

# --- D4 原子写：失败不产半截锁、tmp 清理、原锁字节不变 ---------------------------
$af = New-CaseDir "stale"
$afLock = Join-Path $af "matum.lock"
$origLock = "version = 1`n`n[[package]]`nname = `"acme.json`"`nversion = `"1.2.3`"`nsource = `"registry:acme.json`"`nchecksum = `"$sumJson`"`n"
Write-Text $afLock $origLock
$afBad = @("--manifest", "tests/lockwrite/cases/git_uncached/matum.toml", "--update-lock", $afLock, "--registry", $reg)
$afRun = Invoke-Raw $afBad
$afAfter = Read-Text $afLock
$afTmps = Get-TmpFiles $af
$afOk = ($afRun.Exit -ne 0 -and $afRun.Err -match "cannot compute checksum for 'https://example.com/util.git': run --fetch first" -and
         $afAfter -eq $origLock -and $afTmps.Count -eq 0)
Add-CustomResult "lockwrite/d4_atomic_failure" $afOk `
    "nonzero exit + D3 diagnostic + original lock bytes unchanged + 0 tmp files" `
    "exit=$($afRun.Exit) err=$($afRun.Err.Trim()) unchanged=$($afAfter -eq $origLock) tmps=$($afTmps.Count)" `
    "$Compiler --manifest <git_uncached>/matum.toml --update-lock <existing.lock>"

# --- D4 原子写：全量重写（旧条目不保留）+ 确定性 + rename 覆盖 -------------------
$as = New-CaseDir "stale"
$asLock = Join-Path $as "custom.lock"
Write-Text $asLock "version = 1`n`n[[package]]`nname = `"obsolete.pkg`"`nversion = `"9.9.9`"`nsource = `"registry:obsolete.pkg`"`nchecksum = `"$sumJson`"`n"
$asArgs = @("--manifest", (Join-Path $as "matum.toml"), "--update-lock", $asLock, "--registry", $reg)
$asRun1 = Invoke-Raw $asArgs
$asBytes1 = Read-Text $asLock
$asRun2 = Invoke-Raw $asArgs
$asBytes2 = Read-Text $asLock
$asExpect = "version = 1`n`n[[package]]`nname = `"acme.json`"`nversion = `"1.2.3`"`nsource = `"registry:acme.json`"`nchecksum = `"$sumJson`"`n"
$asTmps = Get-TmpFiles $as
$asOk = ($asRun1.Exit -eq 0 -and $asRun2.Exit -eq 0 -and $asBytes1 -eq $asExpect -and
         $asBytes2 -eq $asExpect -and $asTmps.Count -eq 0)
Add-CustomResult "lockwrite/d4_atomic_success" $asOk $asExpect `
    "exit=$($asRun1.Exit)/$($asRun2.Exit) bytes1=[$asBytes1] bytes2=[$asBytes2] tmps=$($asTmps.Count)" `
    "$Compiler --manifest <tmp>/stale/matum.toml --update-lock <custom.lock>"

# --- D5 --locked：锁存在且一致 → 放行、不写锁 ----------------------------------
$lk = New-CaseDir "stale"
$lkLock = Join-Path $lk "matum.lock"
Write-Text $lkLock $origLock
$lkArgs = @("--manifest", (Join-Path $lk "matum.toml"), "--locked", "--verify-lock", $lkLock, "--registry", $reg)
$lkRun = Invoke-Raw $lkArgs
$lkExpect = "dep=json source=registry:acme.json version=1.2.3`nverified=1"
$lkOk = ($lkRun.Exit -eq 0 -and $lkRun.Out.Trim() -eq $lkExpect -and (Read-Text $lkLock) -eq $origLock)
Add-CustomResult "lockwrite/d5_locked_ok" $lkOk "exit=0 stdout=`"$lkExpect`", lock unchanged" `
    "exit=$($lkRun.Exit) stdout=$($lkRun.Out.Trim()) err=$($lkRun.Err.Trim()) lock_unchanged=$((Read-Text $lkLock) -eq $origLock)" `
    "$Compiler --manifest <tmp>/stale/matum.toml --locked --verify-lock <matum.lock>"

# --- D5 --locked：锁过期 → 固定文案，不改写锁 -----------------------------------
$lo = New-CaseDir "stale"
$loLock = Join-Path $lo "matum.lock"
$loStale = "version = 1`n`n[[package]]`nname = `"obsolete.pkg`"`nversion = `"9.9.9`"`nsource = `"registry:obsolete.pkg`"`nchecksum = `"$sumJson`"`n"
Write-Text $loLock $loStale
$loArgs = @("--manifest", (Join-Path $lo "matum.toml"), "--locked", "--verify-lock", $loLock, "--registry", $reg)
$loRun = Invoke-Raw $loArgs
$loOk = ($loRun.Exit -ne 0 -and $loRun.Err -match "lock file is out of date, run --update-lock" -and
         (Read-Text $loLock) -eq $loStale)
Add-CustomResult "lockwrite/d5_locked_out_of_date" $loOk `
    "nonzero exit + 'lock file is out of date, run --update-lock' + lock unchanged" `
    "exit=$($loRun.Exit) err=$($loRun.Err.Trim()) lock_unchanged=$((Read-Text $loLock) -eq $loStale)" `
    "$Compiler --manifest <tmp>/stale/matum.toml --locked --verify-lock <stale.lock>"

# --- D6 --frozen：缺锁条目 → 固定文案，不求解不获取 -----------------------------
$fm = New-CaseDir "frozen"
$fmLock = Join-Path $fm "partial.lock"
$fmPartial = "version = 1`n`n[[package]]`nname = `"acme.json`"`nversion = `"1.2.3`"`nsource = `"registry:acme.json`"`nchecksum = `"$sumJson`"`n"
Write-Text $fmLock $fmPartial
$fmArgs = @("--manifest", (Join-Path $fm "matum.toml"), "--frozen", "--verify-lock", $fmLock, "--registry", $reg)
$fmRun = Invoke-Raw $fmArgs
$fmOk = ($fmRun.Exit -ne 0 -and $fmRun.Err -match "no lock entry for 'beta.util'" -and
         (Read-Text $fmLock) -eq $fmPartial)
Add-CustomResult "lockwrite/d6_frozen_missing_entry" $fmOk `
    "nonzero exit + 'no lock entry for ''beta.util''' + lock unchanged" `
    "exit=$($fmRun.Exit) err=$($fmRun.Err.Trim()) lock_unchanged=$((Read-Text $fmLock) -eq $fmPartial)" `
    "$Compiler --manifest <tmp>/frozen/matum.toml --frozen --verify-lock <partial.lock>"

# --- D6 --frozen：锁齐备 → 放行（锁为唯一真相） ---------------------------------
$fo = New-CaseDir "frozen"
$foLock = Join-Path $fo "matum.lock"
Write-Text $foLock "version = 1`n`n[[package]]`nname = `"acme.json`"`nversion = `"1.2.3`"`nsource = `"registry:acme.json`"`nchecksum = `"$sumJson`"`n`n[[package]]`nname = `"beta.util`"`nversion = `"2.0.0`"`nsource = `"registry:beta.util`"`nchecksum = `"$sumUtil`"`n"
$foArgs = @("--manifest", (Join-Path $fo "matum.toml"), "--frozen", "--verify-lock", $foLock, "--registry", $reg)
$foRun = Invoke-Raw $foArgs
$foExpect = "dep=json source=registry:acme.json version=1.2.3`ndep=util source=registry:beta.util version=2.0.0`nverified=2"
$foOk = ($foRun.Exit -eq 0 -and $foRun.Out.Trim() -eq $foExpect)
Add-CustomResult "lockwrite/d6_frozen_ok" $foOk "exit=0 stdout=`"$foExpect`"" `
    "exit=$($foRun.Exit) stdout=$($foRun.Out.Trim()) err=$($foRun.Err.Trim())" `
    "$Compiler --manifest <tmp>/frozen/matum.toml --frozen --verify-lock <matum.lock>"

# --- ADR-0046：非法叶子组合必须被 --lock 拒绝 --------------------------------—
$bl = Join-Path $WorkDir "bad_leaf.lock"
$blText = "version = 1`n`n[[package]]`nname = `"local:../leaf`"`nversion = `"1.0.0`"`nsource = `"local:../leaf`"`nchecksum = `"$sumLeaf`"`n"
Write-Text $bl $blText
$blRun = Invoke-Raw @("--lock", $bl)
$blOk = ($blRun.Exit -ne 0 -and $blRun.Err -match "invalid leaf entry")
Add-CustomResult "lockwrite/leaf_bad_combo" $blOk `
    "nonzero exit + 'invalid leaf entry'" "exit=$($blRun.Exit) err=$($blRun.Err.Trim())" `
    "$Compiler --lock <bad_leaf.lock>"

# --- SL-07 / TC-0143：依赖声明顺序不同仍写出逐字节一致的锁 ---------------------
$s7a = New-CaseDir "d1"
$s7b = New-CaseDir "d1"
$s7bManifest = Join-Path $s7b "matum.toml"
Write-Text $s7bManifest "[package]`nname = `"app`"`nid = `"demo.app`"`nversion = `"1.0.0`"`ndependencies = { util = `"registry:beta.util@2.0.0`", json = `"registry:acme.json@1.2.3`" }`n"
$s7aRun = Invoke-Raw @("--manifest", (Join-Path $s7a "matum.toml"), "--update-lock", "--registry", $reg)
$s7bRun = Invoke-Raw @("--manifest", $s7bManifest, "--update-lock", "--registry", $reg)
$s7aText = Read-Text (Join-Path $s7a "matum.lock")
$s7bText = Read-Text (Join-Path $s7b "matum.lock")
$s7Ok = ($s7aRun.Exit -eq 0 -and $s7bRun.Exit -eq 0 -and
         $s7aText -eq $d1Expect -and $s7bText -eq $d1Expect)
Add-CustomResult "lockwrite/sl07_input_order_independent" $s7Ok $d1Expect `
    "a=[$s7aText] b=[$s7bText] exit=$($s7aRun.Exit)/$($s7bRun.Exit)" `
    "$Compiler --manifest <tmp>/d1/matum.toml --update-lock (two dependency orders)"

$result.Results = @($result.Results) + $cliResults
return $result
