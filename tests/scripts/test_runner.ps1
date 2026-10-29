# test_runner.ps1 — Shared test execution engine for matum
# Provides: Invoke-TestCases
param()

$script:RunnerRoot = $PSScriptRoot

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
                Remove-Item -Recurse -Force $d.FullName -ErrorAction SilentlyContinue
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
    if (-not (Test-Path $TempDir)) { return }
    for ($i = 0; $i -lt 20; $i++) {
        $left = @(Get-ChildItem -Path $TempDir -Force -Directory -Filter ".matum_masm_*" -ErrorAction SilentlyContinue)
        if ($left.Count -eq 0) { return }
        foreach ($d in $left) {
            Remove-Item -Recurse -Force $d.FullName -ErrorAction SilentlyContinue
        }
        Start-Sleep -Milliseconds 50
    }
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
                    -NoNewWindow -Wait -PassThru
                $actualExit = $proc.ExitCode
                $actualOutput = ([System.IO.File]::ReadAllText($outFile, $utf8NoBom)).Trim()
                $errOut = ([System.IO.File]::ReadAllText($errFile, $utf8NoBom)).Trim()
                if ($errOut) { $actualOutput += "`n" + $errOut }
                Remove-Item $inputFile, $outFile, $errFile -ErrorAction SilentlyContinue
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

        } else {
            $compileCmd = "$Compiler $($compileArgs -join ' ')"
            $err = & $Compiler @compileArgs 2>&1
            if ($LASTEXITCODE -eq 0) {
                $runCmd = (Resolve-Path $exe).Path
                $out = & $exe 2>&1
                $actualExit = $LASTEXITCODE
                $actualOutput = ($out -join "`n")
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
