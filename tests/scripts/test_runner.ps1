# test_runner.ps1 — Shared test execution engine for matum
# Provides: Invoke-TestCases
param()

$script:RunnerRoot = $PSScriptRoot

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

    $TempDir = Join-Path $RootDir "tests\_test_tmp"
    New-Item -ItemType Directory -Force -Path $TempDir | Out-Null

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

        # Read source
        $source = ""
        try { $source = Get-Content $file -Raw -ErrorAction Stop } catch { $source = "(unable to read source)" }
        if ($source.Length -gt 8000) { $source = $source.Substring(0, 8000) + "`n... (truncated)" }

        if ($t.Type -eq "compile_error") {
            $compileCmd = "$Compiler -o $exe $file"
            $err = & $Compiler -o $exe $file 2>&1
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
            $compileCmd = "$Compiler -o $exe $file"
            $err = & $Compiler -o $exe $file 2>&1
            if ($LASTEXITCODE -eq 0) {
                $runCmd = (Resolve-Path $exe).Path + " <stdin>"
                $inputFile = Join-Path $TempDir "stdin_input.txt"
                $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
                [System.IO.File]::WriteAllText($inputFile, $t.Input, $utf8NoBom)
                $pinfo = New-Object System.Diagnostics.ProcessStartInfo
                $pinfo.FileName = (Resolve-Path $exe).Path
                $pinfo.RedirectStandardInput = $true
                $pinfo.RedirectStandardOutput = $true
                $pinfo.RedirectStandardError = $true
                $pinfo.UseShellExecute = $false
                $pinfo.CreateNoWindow = $true
                $pinfo.StandardOutputEncoding = $utf8NoBom
                $p = [System.Diagnostics.Process]::Start($pinfo)
                $inputBytes = $utf8NoBom.GetBytes((Get-Content -Raw -Path $inputFile))
                $p.StandardInput.BaseStream.Write($inputBytes, 0, $inputBytes.Length)
                $p.StandardInput.Close()
                $actualOutput = $p.StandardOutput.ReadToEnd().Trim()
                $errOut = $p.StandardError.ReadToEnd().Trim()
                if ($errOut) { $actualOutput += "`n" + $errOut }
                $p.WaitForExit()
                $actualExit = $p.ExitCode
                $p.Dispose()
                Remove-Item $inputFile -ErrorAction SilentlyContinue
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
            $compileCmd = "$Compiler -o $exe $file"
            $err = & $Compiler -o $exe $file 2>&1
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

    return @{
        Passed = $passed
        Failed = $failed
        Total = ($passed + $failed)
        Results = $results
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
