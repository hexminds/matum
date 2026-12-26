# test_runner.ps1 — Shared test execution engine for matum
# Provides: Invoke-TestCases
param()

$script:RunnerRoot = $PSScriptRoot

# 被测程序的最长运行时间。用例一旦死循环，没有超时就会让整套测试永久挂住，
# 日志上看不出是"挂了"还是"很慢"（BUG-009）。可用环境变量覆盖。
$script:RunTimeoutSec = if ($env:MATUM_RUN_TIMEOUT_SEC) { [int]$env:MATUM_RUN_TIMEOUT_SEC } else { 60 }

# 临时文件清理一律走这里：清理失败（如宿主对批量删除设了配额）只警告一次，
# 不能让"删不掉临时文件"把整套测试中断掉——那会让结果变成"没跑完"而不是"跑完了"。
$script:CleanupWarned = $false
$script:CleanupDisabled = $false

function Remove-PathSafe {
    param(
        [Parameter(Mandatory)][string]$Path,
        [switch]$Recurse
    )
    if ($script:CleanupDisabled) { return }
    if (-not (Test-Path -LiteralPath $Path)) { return }
    try {
        if ($Recurse) {
            Remove-Item -LiteralPath $Path -Recurse -Force -ErrorAction Stop
        } else {
            Remove-Item -LiteralPath $Path -Force -ErrorAction Stop
        }
    } catch {
        # 一次失败就认定本环境不允许清理，后续直接短路：
        # 既不再重复抛异常，也不在重试循环里空等。
        $script:CleanupDisabled = $true
        if (-not $script:CleanupWarned) {
            $script:CleanupWarned = $true
            Write-Host ""
            Write-Host "  [warn] 临时文件清理被环境拒绝，本轮不再尝试清理（不影响用例判定）：" -ForegroundColor Yellow
            Write-Host "         $($_.Exception.Message)" -ForegroundColor DarkYellow
        }
    }
}

# Convert a category name into a safe directory name (e.g. "I/O" -> "I_O")
function ConvertTo-SafeDirName {
    param([string]$Name)
    $safe = ($Name -replace '[^A-Za-z0-9_-]+', '_').Trim('_')
    if (-not $safe) { $safe = "suite" }
    return $safe
}

# Remove old per-run work directories under tests/_test_tmp whose owning
# process has exited (directory names end in "-<pid>"). Directories whose
# PID is still alive belong to concurrently running suites and are kept.
function Remove-StaleTestWorkDirs {
    param([string]$BaseDir)
    if (-not (Test-Path $BaseDir)) { return }
    $dirs = @(Get-ChildItem -Path $BaseDir -Force -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '-(\d+)$' })
    foreach ($d in $dirs) {
        if ($d.Name -match '-(\d+)$') {
            $ownerPid = [int]$Matches[1]
            $alive = Get-Process -Id $ownerPid -ErrorAction SilentlyContinue
            if (-not $alive) {
                # 单个陈旧目录被外部进程/杀软占锁时仅跳过该目录，不拉闸本轮全局清理
                try {
                    Remove-Item -LiteralPath $d.FullName -Recurse -Force -ErrorAction Stop
                } catch { }
            }
        }
    }
}

# Create an isolated per-run work directory tests/_test_tmp/<category>-<pid>/
# so that multiple suites (or multiple instances of the same suite) can run
# concurrently without interfering with each other:
# - build artifacts *_test.exe and stdin_*.txt stay in their own directory;
# - the compiler creates its .matum_masm_* intermediate directories next to
#   the output exe, so they are isolated too, and Remove-StaleMasmDirs only
#   sweeps this directory instead of killing another suite's active
#   assembler/linker work directory.
function New-TestWorkDir {
    param(
        [string]$RootDir,
        [string]$Category = ""
    )
    $base = Join-Path $RootDir "tests\_test_tmp"
    New-Item -ItemType Directory -Force -Path $base | Out-Null
    Remove-StaleTestWorkDirs -BaseDir $base
    $dir = Join-Path $base ("{0}-{1}" -f (ConvertTo-SafeDirName $Category), $PID)
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    return $dir
}

# Remove leftover MASM temporary working directories that the compiler creates for
# each ml64/link invocation. The compiler deletes them itself, but the linker and
# script-policy probe files can stay locked while the child process is still alive,
# so sweep them here as well (this runs after the compiler has exited).
function Remove-StaleMasmDirs {
    param([string]$TempDir)
    if ($script:CleanupDisabled) { return }
    if (-not (Test-Path $TempDir)) { return }
    for ($i = 0; $i -lt 20; $i++) {
        $left = @(Get-ChildItem -Path $TempDir -Force -Directory -Filter ".matum_masm_*" -ErrorAction SilentlyContinue)
        if ($left.Count -eq 0) { return }
        foreach ($d in $left) {
            Remove-PathSafe -Path $d.FullName -Recurse
        }
        if ($script:CleanupDisabled) { return }
        Start-Sleep -Milliseconds 50
    }
}

# Capture the compiler's intermediate representations for one test case:
# token sequence (--tokens), AST (--ast), three-address code (--ir) and
# block-argument SSA (--ssa). The dump uses -S with a throwaway .asm path so
# it never assembles/links.
# Returns a hashtable with Tokens / Ast / Ir / Ssa strings (empty when the
# compilation stopped before that stage, e.g. compile_error cases).
function Get-CompilerDumpText {
    param(
        [Parameter(Mandatory)][string]$Compiler,
        [string[]]$CompilerArgs = @(),
        [Parameter(Mandatory)][string]$File,
        [Parameter(Mandatory)][string]$TempDir
    )
    $out = @{ Tokens = ""; Ast = ""; Ir = ""; Ssa = "" }
    $dumpAsm = Join-Path $TempDir ("dump_" + [guid]::NewGuid().ToString("N") + ".asm")
    $dumpArgs = @("--tokens", "--ast", "--ir", "--ssa", "-S", "-c", $dumpAsm) + @($CompilerArgs) + @($File)
    $raw = ""
    try {
        # 丢弃 stderr（诊断信息），只保留中间表示文本
        $raw = (& $Compiler @dumpArgs 2>$null | Out-String)
    } catch {
        $raw = ""
    }
    Remove-PathSafe -Path $dumpAsm
    if (-not $raw) { return $out }

    # 每个阶段以行首标记开始："=== Tokens (N) ==="、"=== AST ==="、
    # "=== IR (TAC) ==="、"=== IR (SSA) ==="
    $marker = [regex]'(?m)^=== (Tokens \([0-9]+\)|AST|IR \(TAC\)|IR \(SSA\)) ===\r?\n'
    $parts = $marker.Split($raw)
    for ($i = 1; $i + 1 -lt $parts.Length; $i += 2) {
        $label = $parts[$i]
        $text = $parts[$i + 1].TrimEnd()
        if ($label -match '^Tokens') { $key = 'Tokens' }
        elseif ($label -eq 'AST') { $key = 'Ast' }
        elseif ($label -eq 'IR (TAC)') { $key = 'Ir' }
        else { $key = 'Ssa' }
        $limit = 20000
        if ($text.Length -gt $limit) {
            $text = $text.Substring(0, $limit) + "`n... (输出过长，已截断)"
        }
        $out[$key] = $text
    }
    return $out
}

function Invoke-TestCases {
    param(
        [Parameter(Mandatory)]
        [array]$TestCases,
        [Parameter(Mandatory)]
        [string]$Compiler,
        [string]$RootDir,
        [string]$Category = ""
    )

    $ErrorActionPreference = "Continue"
    [Console]::OutputEncoding = [System.Text.Encoding]::UTF8

    if (-not $RootDir) {
        $RootDir = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
    }

    $TempDir = New-TestWorkDir -RootDir $RootDir -Category $Category

    $passed = 0
    $failed = 0
    $results = @()

    if ($Category) {
        Write-Host ""
        Write-Host "--- $Category ---" -ForegroundColor Magenta
    }

    foreach ($t in $TestCases) {
        $name = $t.Name
        $file = Join-Path $RootDir $t.File
        $exe = Join-Path $TempDir ([IO.Path]::GetFileNameWithoutExtension($t.File) + "_test.exe")
        $actualExit = -1
        $actualOutput = ""
        $status = "FAIL"

        if (-not (Test-Path $file)) {
            Write-Host "  [SKIP] $name (file not found)" -ForegroundColor DarkGray
            continue
        }

        # 可选：按编译器跳过。SkipCompiler 为正则，匹配编译路径（如 "matumc" 表示
        # 仅 C11 stage0 前端），用于跳过某前端尚不支持的语法/能力的用例（BUG-036）。
        if ($t.ContainsKey("SkipCompiler") -and $t.SkipCompiler -and $Compiler -match $t.SkipCompiler) {
            Write-Host "  [SKIP] $name (compiler skipped: $($t.SkipCompiler))" -ForegroundColor DarkGray
            continue
        }

        Write-Host "  $name ... " -ForegroundColor White -NoNewline

        $sw = [System.Diagnostics.Stopwatch]::StartNew()
        $compileCmd = ""
        $runCmd = ""
        $compileOutput = ""
        $duration = 0

        # Per-case compiler arguments and environment variables (optional)
        $compilerArgs = @()
        if ($t.ContainsKey("CompilerArgs") -and $t.CompilerArgs) {
            $compilerArgs = @($t.CompilerArgs)
        }
        $savedEnv = @{}
        if ($t.ContainsKey("Env") -and $t.Env) {
            foreach ($k in $t.Env.Keys) {
                $savedEnv[$k] = [Environment]::GetEnvironmentVariable($k, "Process")
                [Environment]::SetEnvironmentVariable($k, [string]$t.Env[$k], "Process")
            }
        }

        # 单用例超时覆盖（可选）：死循环回归用例只等几秒，
        # 不必把全局 60s 的白等时间摊进每一次全量测试。
        $caseTimeoutSec = $script:RunTimeoutSec
        if ($t.ContainsKey("TimeoutSec") -and $t.TimeoutSec) {
            $caseTimeoutSec = [int]$t.TimeoutSec
        }
        $compileArgs = @($compilerArgs) + @("-o", $exe, $file)

        # Read source（按 UTF-8 读取，避免 PS5.1 默认 ANSI 导致中文注释乱码，
        # 同时也避免 Get-Content 返回带 PSPath 等附加属性的对象被序列化成 JSON 对象）
        $source = ""
        try { $source = [System.IO.File]::ReadAllText($file, [System.Text.Encoding]::UTF8) } catch { $source = "(unable to read source)" }
        if ($source.Length -gt 8000) { $source = $source.Substring(0, 8000) + "`n... (truncated)" }

        if ($t.Type -eq "compile_error") {
            $compileCmd = "$Compiler $($compileArgs -join ' ')"
            $err = & $Compiler @compileArgs 2>&1
            $actualExit = $LASTEXITCODE
            $actualOutput = ($err -join "`n")
            $compileOutput = $actualOutput
            $duration = $sw.ElapsedMilliseconds
            $expect = $t.ExpectErrors
            if ($actualOutput -match [regex]::Escape($expect)) {
                $status = "PASS"
                Write-Host "PASS" -ForegroundColor Green
            } else {
                Write-Host "FAIL" -ForegroundColor Red
            }

        } elseif ($t.Type -eq "run_input") {
            $compileCmd = "$Compiler $($compileArgs -join ' ')"
            $err = & $Compiler @compileArgs 2>&1
            if ($LASTEXITCODE -eq 0) {
                $runCmd = (Resolve-Path $exe).Path + " <stdin>"
                $inputFile = Join-Path $TempDir "stdin_input.txt"
                $outFile   = Join-Path $TempDir "stdin_stdout.txt"
                $errFile   = Join-Path $TempDir "stdin_stderr.txt"
                $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
                [System.IO.File]::WriteAllText($inputFile, $t.Input, $utf8NoBom)
                # 用文件重定向作为 stdin，避免 PowerShell 5.1 的 StandardInput
                # StreamWriter 在写管道时注入 UTF-8 BOM 的问题。
                $proc = Start-Process -FilePath (Resolve-Path $exe).Path `
                    -RedirectStandardInput $inputFile `
                    -RedirectStandardOutput $outFile `
                    -RedirectStandardError $errFile `
                    -NoNewWindow -PassThru
                # PS 5.1 (.NET Framework) 必须先访问一次 Handle，否则 WaitForExit 后 ExitCode 为 $null
                $null = $proc.Handle
                $timedOut = $false
                if (-not $proc.WaitForExit($caseTimeoutSec * 1000)) {
                    $timedOut = $true
                    try { $proc.Kill() } catch { }
                    $null = $proc.WaitForExit(5000)
                }
                $actualExit = if ($timedOut) { -1 } else { $proc.ExitCode }
                $actualOutput = ([System.IO.File]::ReadAllText($outFile, $utf8NoBom)).Trim()
                $errOut = ([System.IO.File]::ReadAllText($errFile, $utf8NoBom)).Trim()
                if ($errOut) { $actualOutput += "`n" + $errOut }
                if ($timedOut) {
                    $actualOutput = "[TIMEOUT after $($caseTimeoutSec)s]`n" + $actualOutput
                }
                Remove-PathSafe -Path $inputFile
                Remove-PathSafe -Path $outFile
                Remove-PathSafe -Path $errFile
            } else {
                $actualOutput = ($err -join "`n")
                $actualExit = $LASTEXITCODE
                $compileOutput = $actualOutput
            }
            $duration = $sw.ElapsedMilliseconds
            $actualOutput = $actualOutput -replace "`r`n", "`n" -replace "`r", "`n"
            $expectOut = $t.ExpectOutput -replace '`n', [Environment]::NewLine
            $expectOut = $expectOut -replace "`r`n", "`n" -replace "`r", "`n"
            if ($actualExit -eq 0 -and $actualOutput.Trim() -eq $expectOut.Trim()) {
                $status = "PASS"
                Write-Host "PASS" -ForegroundColor Green
            } else {
                Write-Host "FAIL" -ForegroundColor Red
            }

        } elseif ($t.Type -eq "asm_expect") {
            # 汇编符号断言：-S -c <tmp.asm> 编译两次（不同临时产物路径），
            # 断言 ExpectAsm 每个模式在两次产物中出现次数 >= ExpectAsmMin，
            # 且两次提取出的 __T<8hex> 实例符号集合一致。
            $expectAsm = @()
            if ($t.ContainsKey("ExpectAsm") -and $t.ExpectAsm) { $expectAsm = @($t.ExpectAsm) }
            $minCount = 1
            if ($t.ContainsKey("ExpectAsmMin") -and $t.ExpectAsmMin) { $minCount = [int]$t.ExpectAsmMin }
            $asmOk = $true
            $asmDetail = ""
            $symSets = @()
            for ($round = 0; $round -lt 2; $round++) {
                $asmFile = Join-Path $TempDir ("asm_" + [guid]::NewGuid().ToString("N") + ".asm")
                $asmArgs = @("-S", "-c", $asmFile) + @($compilerArgs) + @($file)
                if ($round -eq 0) { $compileCmd = "$Compiler $($asmArgs -join ' ')" }
                $asmErr = & $Compiler @asmArgs 2>&1
                $asmExit = $LASTEXITCODE
                $asmText = ""
                if (Test-Path -LiteralPath $asmFile) {
                    $asmText = [System.IO.File]::ReadAllText($asmFile)
                }
                Remove-PathSafe -Path $asmFile
                if ($asmExit -ne 0 -or -not $asmText) {
                    $asmOk = $false
                    $asmDetail += "round $round compile failed (exit=$asmExit): " + ($asmErr -join "`n") + "`n"
                    $symSets += ""
                } else {
                    foreach ($pat in $expectAsm) {
                        $cnt = ([regex]::Matches($asmText, [regex]::Escape($pat))).Count
                        if ($cnt -lt $minCount) {
                            $asmOk = $false
                            $asmDetail += "round $round pattern '$pat' count=$cnt (min=$minCount)`n"
                        }
                    }
                    $found = ([regex]::Matches($asmText, '[A-Za-z_][A-Za-z0-9_]*__T[0-9a-f]{8}') |
                        ForEach-Object { $_.Value } | Sort-Object -Unique) -join ','
                    $symSets += $found
                }
            }
            if ($symSets.Count -eq 2 -and $symSets[0] -ne $symSets[1]) {
                $asmOk = $false
                $asmDetail += "symbol set differs between compilations: '$($symSets[0])' vs '$($symSets[1])'`n"
            }
            if ($symSets.Count -ge 1 -and -not $symSets[0]) {
                $asmOk = $false
                $asmDetail += "no __T<8hex> symbol found in asm`n"
            }
            $actualOutput = $asmDetail
            $compileOutput = $asmDetail
            $duration = $sw.ElapsedMilliseconds
            if ($asmOk) {
                $status = "PASS"
                Write-Host "PASS" -ForegroundColor Green
            } else {
                Write-Host "FAIL" -ForegroundColor Red
            }

        } elseif ($t.Type -eq "ssa_expect") {
            # --ssa 观察器断言：-S -c <tmp.asm> 编译，捕获 stdout 的块参数 SSA
            # dump，断言 ExpectSsa 每个模式在输出中出现次数 >= ExpectSsaMin。
            $expectSsa = @()
            if ($t.ContainsKey("ExpectSsa") -and $t.ExpectSsa) { $expectSsa = @($t.ExpectSsa) }
            $minCount = 1
            if ($t.ContainsKey("ExpectSsaMin") -and $t.ExpectSsaMin) { $minCount = [int]$t.ExpectSsaMin }
            $ssaOk = $true
            $ssaDetail = ""
            $asmFile = Join-Path $TempDir ("ssa_" + [guid]::NewGuid().ToString("N") + ".asm")
            $ssaArgs = @("--ssa", "-S", "-c", $asmFile) + @($compilerArgs) + @($file)
            $compileCmd = "$Compiler $($ssaArgs -join ' ')"
            $ssaOut = (& $Compiler @ssaArgs 2>$null | Out-String)
            $ssaExit = $LASTEXITCODE
            Remove-PathSafe -Path $asmFile
            if ($ssaExit -ne 0 -or -not $ssaOut) {
                $ssaOk = $false
                $ssaDetail += "compile failed (exit=$ssaExit)`n"
            } else {
                foreach ($pat in $expectSsa) {
                    $cnt = ([regex]::Matches($ssaOut, [regex]::Escape($pat))).Count
                    if ($cnt -lt $minCount) {
                        $ssaOk = $false
                        $ssaDetail += "pattern '$pat' count=$cnt (min=$minCount)`n"
                    }
                }
            }
            $actualOutput = $ssaDetail
            $compileOutput = $ssaDetail
            $duration = $sw.ElapsedMilliseconds
            if ($ssaOk) {
                $status = "PASS"
                Write-Host "PASS" -ForegroundColor Green
            } else {
                Write-Host "FAIL" -ForegroundColor Red
            }

        } else {
            $compileCmd = "$Compiler $($compileArgs -join ' ')"
            $err = & $Compiler @compileArgs 2>&1
            if ($LASTEXITCODE -eq 0) {
                $runCmd = (Resolve-Path $exe).Path
                $runTag = [guid]::NewGuid().ToString("N")
                $outFile = Join-Path $TempDir "run_$runTag.out"
                $errFile = Join-Path $TempDir "run_$runTag.err"
                $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
                $proc = Start-Process -FilePath (Resolve-Path $exe).Path `
                    -RedirectStandardOutput $outFile `
                    -RedirectStandardError $errFile `
                    -NoNewWindow -PassThru
                # PS 5.1 (.NET Framework) 必须先访问一次 Handle，否则 WaitForExit 后 ExitCode 为 $null
                $null = $proc.Handle
                $timedOut = $false
                if (-not $proc.WaitForExit($caseTimeoutSec * 1000)) {
                    $timedOut = $true
                    try { $proc.Kill() } catch { }
                    $null = $proc.WaitForExit(5000)
                }
                $actualExit = if ($timedOut) { -1 } else { $proc.ExitCode }
                $actualOutput = ([System.IO.File]::ReadAllText($outFile, $utf8NoBom)).Trim()
                $runErr = ([System.IO.File]::ReadAllText($errFile, $utf8NoBom)).Trim()
                if ($runErr) { $actualOutput += "`n" + $runErr }
                if ($timedOut) {
                    $actualOutput = "[TIMEOUT after $($caseTimeoutSec)s]`n" + $actualOutput
                }
                Remove-PathSafe -Path $outFile
                Remove-PathSafe -Path $errFile
            } else {
                $actualOutput = ($err -join "`n")
                $actualExit = $LASTEXITCODE
                $compileOutput = ($err -join "`n")
            }
            $duration = $sw.ElapsedMilliseconds
            $actualOutput = $actualOutput -replace "`r`n", "`n" -replace "`r", "`n"
            $expectOut = $t.ExpectOutput -replace '`n', [Environment]::NewLine
            $expectOut = $expectOut -replace "`r`n", "`n" -replace "`r", "`n"
            $expectedExit = if ($t.ContainsKey("ExpectExit")) { $t.ExpectExit } else { 0 }
            if ($expectedExit -eq $actualExit -and $actualOutput.Trim() -eq $expectOut.Trim()) {
                $status = "PASS"
                Write-Host "PASS" -ForegroundColor Green
            } else {
                Write-Host "FAIL (exit=$actualExit)" -ForegroundColor Red
            }
        }

        if ($status -eq "PASS") { $passed++ } else { $failed++ }

        # 仅在需要生成 HTML 报告时采集中间表示（token / AST / IR / SSA），
        # -NoReport 模式下跳过该次额外编译以大幅缩短全量测试耗时。
        if ($env:MATUM_TEST_NO_REPORT -eq "1") {
            $dumps = @{ Tokens = ""; Ast = ""; Ir = ""; Ssa = "" }
        } else {
            $dumps = Get-CompilerDumpText -Compiler $Compiler -CompilerArgs $compilerArgs `
                -File $file -TempDir $TempDir
        }

        foreach ($k in $savedEnv.Keys) {
            [Environment]::SetEnvironmentVariable($k, $savedEnv[$k], "Process")
        }

        $results += @{
            Name           = $name
            Type           = $t.Type
            Expected       = if ($t.Type -eq "compile_error") { "(error) $($t.ExpectErrors)" } else { $t.ExpectOutput -replace '`n','\n' }
            Actual         = $actualOutput
            Status         = $status
            Duration       = $duration
            Source         = $source
            CompileCommand = $compileCmd
            RunCommand     = $runCmd
            Input          = if ($t.Input) { $t.Input } else { "" }
            CompileOutput  = $compileOutput
            Tokens         = $dumps.Tokens
            Ast            = $dumps.Ast
            Ir             = $dumps.Ir
            Ssa            = $dumps.Ssa
        }
    }

    Remove-StaleMasmDirs -TempDir $TempDir

    return @{
        Passed = $passed
        Failed = $failed
        Total = ($passed + $failed)
        Results = $results
        # Isolated per-run work directory used by this suite, exposed so
        # callers (e.g. the bootstrap stage1 extra tests) can reuse it while
        # staying isolated from concurrently running suites.
        WorkDir = $TempDir
    }
}

function Write-TestSummary {
    param(
        [array]$Categories
    )

    $totalPassed = 0
    $totalFailed = 0

    Write-Host ""
    Write-Host "============================================================" -ForegroundColor Cyan
    Write-Host "  matum test suite — results" -ForegroundColor Cyan
    Write-Host "============================================================" -ForegroundColor Cyan

    foreach ($cat in $Categories) {
        $totalPassed += $cat.Passed
        $totalFailed += $cat.Failed
    }

    $grandTotal = $totalPassed + $totalFailed
    Write-Host "  Total: $grandTotal  |  " -NoNewline
    Write-Host "Passed: $totalPassed" -ForegroundColor Green -NoNewline
    Write-Host "  |  " -NoNewline
    if ($totalFailed -gt 0) {
        Write-Host "Failed: $totalFailed" -ForegroundColor Red
    } else {
        Write-Host "Failed: $totalFailed" -ForegroundColor Gray
    }
    Write-Host ""

    if ($totalFailed -gt 0) {
        exit 1
    }
    exit 0
}
