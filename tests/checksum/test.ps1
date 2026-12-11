# tests/checksum/test.ps1 — package source-tree checksum (TC-0032 / T-16 ①d)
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

# --- 错误路径：共享 runner 的 compile_error 断言（stderr 诊断匹配，字面量子串） ---
$TestCases = @(
    @{
        Name     = "checksum/missing_dir"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--checksum", "tests/checksum/no_such_dir")
        ExpectErrors = "error: cannot read directory 'tests/checksum/no_such_dir'"
    }
    @{
        Name     = "checksum/not_a_dir"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--checksum", "tests/checksum/single/a.txt")
        ExpectErrors = "error: 'tests/checksum/single/a.txt' is not a directory"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Tree Checksum"

# --- 正例：被测对象是编译器自身的 stdout，故在本套件内断言。
# 期望摘要由 Python hashlib 按 ADR-0019 D3 口径独立算出（tests/checksum/_gen.py 已删除，
# 算法见该卡「实现要点」）；`single` 的内层摘要 ba7816bf… 即标准向量 sha256("abc")。
$cliCases = @(
    @{
        Name         = "checksum/tree"
        Args         = @("--checksum", "tests/checksum/tree")
        ExpectOutput = "sha256:c171ba76024282fb95a736e3bb3ade9c2b3a89da16865e67c6987ceed6a3af60"
    }
    @{
        Name         = "checksum/single"
        Args         = @("--checksum", "tests/checksum/single")
        ExpectOutput = "sha256:a753b67c2b5c618c87fb544fcca325ccc77777132626e3f3214223c23123ac69"
    }
    @{
        # 只有 .keep：整棵树被排除 → 空记录集 → sha256("") 的已知值
        Name         = "checksum/hidden_only"
        Args         = @("--checksum", "tests/checksum/hidden_only")
        ExpectOutput = "sha256:e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"
    }
)

$cliResults = @()
foreach ($c in $cliCases) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $raw = & $Compiler @($c.Args) 2>&1
    $exit = $LASTEXITCODE
    $sw.Stop()

    $actual = (($raw | Out-String) -replace "`r`n", "`n").Trim()
    $expect = ($c.ExpectOutput -replace '`n', "`n").Trim()
    $pass = ($exit -eq 0 -and $actual -eq $expect)
    if ($pass) { $result.Passed++ } else { $result.Failed++ }
    $result.Total++

    $cliResults += @{
        Name           = $c.Name
        Type           = "cli"
        Expected       = $expect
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

# --- 符号链接必须报错（ADR-0019 D3：不跟随、不参与，遇到即报错）。
# 素材不提交（Windows 的 core.symlinks 默认 false，checkout 会退化成普通文件），
# 改为运行期在临时目录里造一棵树；建不出符号链接时明确标 SKIP，不计入总数。
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("matum_checksum_link_" + [System.Guid]::NewGuid().ToString("N"))
$linkMade = $false
try {
    New-Item -ItemType Directory -Path $tmp -Force | Out-Null
    Set-Content -Path (Join-Path $tmp "target.txt") -Value "x" -NoNewline
    try {
        New-Item -ItemType SymbolicLink -Path (Join-Path $tmp "link.txt") `
            -Target (Join-Path $tmp "target.txt") -ErrorAction Stop | Out-Null
        $linkMade = $true
    } catch {
        $linkMade = $false
    }
} catch {
    $linkMade = $false
}

if ($linkMade) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $raw = & $Compiler --checksum $tmp 2>&1
    $exit = $LASTEXITCODE
    $sw.Stop()
    $actual = (($raw | Out-String) -replace "`r`n", "`n").Trim()
    $expect = "symbolic link 'link.txt' is not allowed in a package tree"
    $pass = ($exit -ne 0 -and $actual.Contains($expect))
    if ($pass) { $result.Passed++ } else { $result.Failed++ }
    $result.Total++
    $cliResults += @{
        Name           = "checksum/symlink"
        Type           = "cli"
        Expected       = "error: $expect"
        Actual         = $actual
        Status         = if ($pass) { "PASS" } else { "FAIL" }
        Duration       = $sw.ElapsedMilliseconds
        Source         = ""
        CompileCommand = "$Compiler --checksum <tmp>"
        RunCommand     = ""
        Input          = ""
        CompileOutput  = if ($pass) { "" } else { $actual }
        Tokens         = ""
        Ast            = ""
        Ir             = ""
    }
    $mark = if ($pass) { "PASS" } else { "FAIL" }
    $color = if ($pass) { "Green" } else { "Red" }
    Write-Host "  checksum/symlink ... $mark" -ForegroundColor $color
    if (-not $pass) {
        Write-Host "    expected: $expect" -ForegroundColor DarkGray
        Write-Host "    actual  : $actual (exit=$exit)" -ForegroundColor DarkGray
    }
} else {
    Write-Host "  checksum/symlink ... SKIP (cannot create symbolic link in this environment)" -ForegroundColor Yellow
}
Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue

$result.Results = @($result.Results) + $cliResults
return $result
