param(
    [string]$Compiler = "",
    [switch]$Verbose,
    [switch]$NoBuild
)

$ErrorActionPreference = "Continue"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$RootDir = Split-Path -Parent $PSScriptRoot
$TestDir = $PSScriptRoot
$TempDir = Join-Path $TestDir "_test_tmp"

if (-not $Compiler) {
    $Candidate = Join-Path $RootDir "build\matumc.exe"
    if (Test-Path $Candidate) {
        $Compiler = $Candidate
    } else {
        $Compiler = Join-Path $RootDir "matumc.exe"
    }
}

function Write-Color($Text, $Color = "White") {
    Write-Host $Text -ForegroundColor $Color -NoNewline
}

function Write-Result($Passed, $Name) {
    if ($Passed) {
        Write-Host "  [PASS] " -ForegroundColor Green -NoNewline
        Write-Host $Name
    } else {
        Write-Host "  [FAIL] " -ForegroundColor Red -NoNewline
        Write-Host $Name
    }
}

$TestCases = @(
    @{
        Name = "examples/hello.mtm"
        File = "examples\hello.mtm"
        ExpectedOutput = "30`n45`n120`n100`n65"
        ExpectedExitCode = 0
    },
    @{
        Name = "tests/hello_world.mtm"
        File = "tests\hello_world.mtm"
        ExpectedOutput = "Hello, World!"
        ExpectedExitCode = 0
    },
    @{
        Name = "tests/test_unicode.mtm"
        File = "tests\test_unicode.mtm"
        ExpectedOutput = "Hello, 世界! 🚀`n42`n中文：你好，matum！`n你好, 🚀`ngreeting = 你好，世界`nname = matum 🚀"
        ExpectedExitCode = 0
    },
    @{
        Name = "tests/test_string.mtm"
        File = "tests\test_string.mtm"
        ExpectedOutput = "3`n98`n1`n0`nabc`nbc"
        ExpectedExitCode = 0
    },
    @{
        Name = "tests/test_stdio.mtm"
        File = "tests\test_stdio.mtm"
        ExpectedOutput = "ABC`n123`ndone"
        ExpectedExitCode = 0
    },
    @{
        Name = "tests/test_input.mtm"
        File = "tests\test_input.mtm"
        InputText = "你好, matum`n"
        ExpectedOutput = "9`n你好, matum"
        ExpectedExitCode = 0
    },
    @{
        Name = "tests/test_arithmetic.mtm"
        File = "tests\test_arithmetic.mtm"
        ExpectedOutput = "3`n7`n20`n3`n2`n14`n40"
        ExpectedExitCode = 0
    },
    @{
        Name = "tests/test_control_flow.mtm"
        File = "tests\test_control_flow.mtm"
        ExpectedOutput = "1`n1`n1`n10`n1`n1"
        ExpectedExitCode = 0
    },
    @{
        Name = "tests/test_functions.mtm"
        File = "tests\test_functions.mtm"
        ExpectedOutput = "10`n720`n55"
        ExpectedExitCode = 0
    },
    @{
        Name = "tests/test_arrays.mtm"
        File = "tests\test_arrays.mtm"
        ExpectedOutput = "10`n50`n150`n65`n66`n67"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_bool.mtm"
        File = "tests\datatypes\test_bool.mtm"
        ExpectedOutput = "1`n0`n2`n1`n1`n1"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_i8.mtm"
        File = "tests\datatypes\test_i8.mtm"
        ExpectedOutput = "0`n127`n100`n1`n42`n50`n30`n70"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_i16.mtm"
        File = "tests\datatypes\test_i16.mtm"
        ExpectedOutput = "0`n32767`n1000`n100`n1000`n2000`n800`n1000"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_i32.mtm"
        File = "tests\datatypes\test_i32.mtm"
        ExpectedOutput = "0`n2147483647`n-1`n-100000`n42`n300000`n10000`n2"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_i64.mtm"
        File = "tests\datatypes\test_i64.mtm"
        ExpectedOutput = "0`n100000`n-1`n-50000`n42`n300000`n10000"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_u8.mtm"
        File = "tests\datatypes\test_u8.mtm"
        ExpectedOutput = "0`n255`n127`n128`n42`n150`n100"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_u16.mtm"
        File = "tests\datatypes\test_u16.mtm"
        ExpectedOutput = "0`n65535`n1000`n32768`n42`n800`n1000"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_u32.mtm"
        File = "tests\datatypes\test_u32.mtm"
        ExpectedOutput = "0`n50000`n100000`n2147483647`n42`n300000`n10000"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_u64.mtm"
        File = "tests\datatypes\test_u64.mtm"
        ExpectedOutput = "0`n200000`n42`n100000`n300000`n10000"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_f32.mtm"
        File = "tests\datatypes\test_f32.mtm"
        ExpectedOutput = "0`n3`n42`n100`n30`n25"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_f64.mtm"
        File = "tests\datatypes\test_f64.mtm"
        ExpectedOutput = "0`n7`n42`n100`n30`n25"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_byte.mtm"
        File = "tests\datatypes\test_byte.mtm"
        ExpectedOutput = "0`n255`n65`n127`n42`n155"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_usize_isize.mtm"
        File = "tests\datatypes\test_usize_isize.mtm"
        ExpectedOutput = "0`n1024`n65536`n42`n300`n0`n-512`n42`n700"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_legacy.mtm"
        File = "tests\datatypes\test_legacy.mtm"
        ExpectedOutput = "42`n-100`n0`n65`n66`n0`n30`n30"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_global_typed.mtm"
        File = "tests\datatypes\test_global_typed.mtm"
        ExpectedOutput = "42`n100000`n255`n50000`n1`n65`n1024`n512`n99`n100"
        ExpectedExitCode = 0
    },
    @{
        Name = "datatypes/test_type_functions.mtm"
        File = "tests\datatypes\test_type_functions.mtm"
        ExpectedOutput = "30`n10`n3000`n300`n150`n30`n60000`n0`n1`n200`n30`n-42`n-10"
        ExpectedExitCode = 0
    }
)

Write-Host ""
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  matum automatic test suite" -ForegroundColor Cyan
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host ""

Push-Location $RootDir

if (-not $NoBuild) {
    Write-Host "[build] Building matumc..." -ForegroundColor Yellow

    if (Test-Path (Join-Path $RootDir "build.ps1")) {
        & (Join-Path $RootDir "build.ps1") 2>&1 | Out-Null
    } elseif (Get-Command cmake -ErrorAction SilentlyContinue) {
        $BuildDir = Join-Path $RootDir "build"
        cmake -B $BuildDir 2>&1 | Out-Null
        cmake --build $BuildDir 2>&1 | Out-Null
    } elseif (Get-Command make -ErrorAction SilentlyContinue) {
        make 2>&1 | Out-Null
    }

    if (-not (Test-Path $Compiler)) {
        Write-Host "[build] ERROR: $Compiler not found" -ForegroundColor Red
        Pop-Location
        exit 1
    }
    Write-Host "[build] $Compiler ready." -ForegroundColor Green
    Write-Host ""
}

if (-not (Test-Path $TempDir)) {
    New-Item -ItemType Directory -Path $TempDir | Out-Null
}

$Passed = 0
$Failed = 0
$Skipped = 0
$Total = $TestCases.Count

foreach ($Test in $TestCases) {
    $TestFile = Join-Path $RootDir $Test.File
    $TestName = $Test.Name
    $ExeName = [System.IO.Path]::GetFileNameWithoutExtension($Test.File) + "_test.exe"
    $ExePath = Join-Path $TempDir $ExeName

    if (-not (Test-Path $TestFile)) {
        Write-Host "  [SKIP] $TestName (file not found)" -ForegroundColor DarkGray
        $Skipped++
        continue
    }

    Write-Host "  Testing: $TestName" -ForegroundColor White

    $CompileOutput = & $Compiler $TestFile -o $ExePath 2>&1
    $CompileExit = $LASTEXITCODE

    if ($CompileExit -ne 0) {
        Write-Result $false $TestName
        Write-Host "         Compile failed (exit code $CompileExit)" -ForegroundColor DarkGray
        if ($Verbose) {
            Write-Host "         $CompileOutput" -ForegroundColor DarkGray
        }
        $Failed++
        continue
    }

    if ($Test.ContainsKey("InputText")) {
        $RunOutput = $Test.InputText | & $ExePath 2>&1
    } else {
        $RunOutput = & $ExePath 2>&1
    }
    $RunExit = $LASTEXITCODE

    $ActualOutput = ($RunOutput -join "`n").Trim()
    $ExpectedOutput = $Test.ExpectedOutput.Trim()

    $OutputMatch = ($ActualOutput -eq $ExpectedOutput)
    $ExitMatch = ($RunExit -eq $Test.ExpectedExitCode)

    if ($OutputMatch -and $ExitMatch) {
        Write-Result $true $TestName
        $Passed++
    } else {
        Write-Result $false $TestName
        if (-not $OutputMatch) {
            Write-Host "         Output mismatch:" -ForegroundColor DarkGray
            Write-Host "           Expected: $ExpectedOutput" -ForegroundColor DarkGray
            Write-Host "           Actual:   $ActualOutput" -ForegroundColor DarkGray
        }
        if (-not $ExitMatch) {
            Write-Host "         Exit code mismatch: expected $($Test.ExpectedExitCode), got $RunExit" -ForegroundColor DarkGray
        }
        $Failed++
    }

    if ($Verbose) {
        Write-Host "         Output: $ActualOutput" -ForegroundColor DarkGray
    }
}

Write-Host ""
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  Results: $Passed passed, $Failed failed, $Skipped skipped (total $Total)" -ForegroundColor Cyan
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host ""

if (Test-Path $TempDir) {
    Remove-Item -Recurse -Force $TempDir
}

Pop-Location

if ($Failed -gt 0) {
    exit 1
}
exit 0
