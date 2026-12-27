# tests/panic/test.ps1 — ADR-0051 / TC-0172: panic builtin and #[panic_handler] contract
# TC-0173 adds the manifest multi-unit handler check (panic/pkg_handler).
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

# 运行器原生用例：run 断言 stdout+stderr 合并输出与进程退出码；compile_error 断言诊断文案片段。
$TestCases = @(
    @{
        Name         = "panic/panic_default"
        File         = "tests/panic/panic_default.mtm"
        Type         = "run"
        ExpectOutput = "before`npanic: boom"
        ExpectExit   = 101
    }
    @{
        Name         = "panic/custom_handler"
        File         = "tests/panic/custom_handler.mtm"
        Type         = "run"
        ExpectOutput = "handler: custom"
        ExpectExit   = 101
    }
    @{
        Name         = "panic/xmod_handler"
        File         = "tests/panic/xmod_handler.mtm"
        Type         = "run"
        ExpectOutput = "xmod: cross"
        ExpectExit   = 101
    }
    @{
        Name         = "panic/err_duplicate"
        File         = "tests/panic/err_duplicate.mtm"
        Type         = "compile_error"
        ExpectErrors = "duplicate #[panic_handler] function"
    }
    @{
        Name         = "panic/err_not_unsafe"
        File         = "tests/panic/err_not_unsafe.mtm"
        Type         = "compile_error"
        ExpectErrors = "must be declared 'unsafe function'"
    }
    @{
        Name         = "panic/err_sig"
        File         = "tests/panic/err_sig.mtm"
        Type         = "compile_error"
        ExpectErrors = "must take exactly one String parameter"
    }
    @{
        Name         = "panic/err_position"
        File         = "tests/panic/err_position.mtm"
        Type         = "compile_error"
        ExpectErrors = "panic_handler attribute must precede a function"
    }
    @{
        Name         = "panic/err_freestanding_missing"
        File         = "tests/panic/err_freestanding_missing.mtm"
        Type         = "compile_error"
        CompilerArgs = @("--target=x64-freestanding")
        ExpectErrors = "freestanding target requires a #[panic_handler] function"
    }
    @{
        Name         = "panic/err_panic_args"
        File         = "tests/panic/err_panic_args.mtm"
        Type         = "compile_error"
        ExpectErrors = "panic() requires 1 argument"
    }
    @{
        Name         = "panic/err_panic_type"
        File         = "tests/panic/err_panic_type.mtm"
        Type         = "compile_error"
        ExpectErrors = "panic() requires a String argument"
    }
    @{
        Name         = "panic/err_8086_panic"
        File         = "tests/panic/err_8086_panic.mtm"
        Type         = "compile_error"
        CompilerArgs = @("--target=8086-rom")
        ExpectErrors = "panic is not supported on the 8086-rom target"
    }
    @{
        Name         = "panic/err_8086_handler"
        File         = "tests/panic/err_8086_handler.mtm"
        Type         = "compile_error"
        CompilerArgs = @("--target=8086-rom")
        ExpectErrors = "'#[panic_handler]' is not supported on the 8086-rom target"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Panic"

# ---- 自定义检查 ----
# 运行器没有通用的「汇编包含」用例类型（asm_expect 专用于 __T<8hex> 泛型实例符号断言），
# 诊断位置又因双前端格式不同（C11 `文件:行:`、L2 `文件:行:列:`）无法用单一字符串断言，
# 故沿用 tests/modules/test.ps1 的做法：自行编译并把结果并入 Invoke-TestCases 的计数。

function Add-PanicCheck {
    param($Result, [string]$Name, [string]$Type, [string]$Expected, [string]$Actual,
          [bool]$Ok, [string]$Command, [string]$Output)
    if ($Ok) { Write-Host "  $Name ... PASS" -ForegroundColor Green }
    else { Write-Host "  $Name ... FAIL" -ForegroundColor Red }
    $Result.Passed += [int]$Ok
    $Result.Failed += [int](-not $Ok)
    $Result.Results = @($Result.Results) + @(@{
        Name           = $Name
        Type           = $Type
        Expected       = $Expected
        Actual         = $Actual
        Status         = if ($Ok) { "PASS" } else { "FAIL" }
        Duration       = 0
        Source         = ""
        CompileCommand = $Command
        RunCommand     = ""
        Input          = ""
        CompileOutput  = $Output
        Tokens         = ""
        Ast            = ""
        Ir             = ""
        Ssa            = ""
    })
}

function Invoke-PanicCompile {
    param([string]$File, [string[]]$CliArgs)
    $out = & $Compiler @CliArgs $File 2>&1 | Out-String
    return @{ Exit = $LASTEXITCODE; Output = $out; Command = "$Compiler $($CliArgs -join ' ') $File" }
}

# 13. freestanding 有处理器：调用处理器后 ud2，处理器收尾也是 ud2。
$fsAsm = Join-Path $result.WorkDir "panic_freestanding_handler.asm"
$fs = Invoke-PanicCompile -File "tests/panic/freestanding_handler_asm.mtm" `
    -CliArgs @("-S", "-c", $fsAsm, "--target=x64-freestanding")
$fsText = if (Test-Path -LiteralPath $fsAsm) { [System.IO.File]::ReadAllText($fsAsm) } else { "" }
Remove-PathSafe -Path $fsAsm
$fsCallOk = ($fs.Exit -eq 0) -and ($fsText -match 'call\s+[A-Za-z0-9_]*fh\b')
$fsUd2 = ([regex]::Matches($fsText, '(?m)^\s*ud2\b')).Count
$fsOk = $fsCallOk -and ($fsUd2 -ge 2)
Add-PanicCheck -Result $result -Name "panic/freestanding_handler_asm" -Type "asm_contains" `
    -Expected "call <…fh> once; ud2 >= 2" `
    -Actual "exit=$($fs.Exit); handler_call=$fsCallOk; ud2=$fsUd2" -Ok $fsOk `
    -Command $fs.Command -Output $fs.Output

# 14. 静态用户程序（Atalanta）：终止走 sys_exit(101)。--user-program 为 C11 驱动选项，L2 不参与。
if ($Compiler -notmatch "l2_stage3") {
    $upAsm = Join-Path $result.WorkDir "panic_user_program_handler.asm"
    $up = Invoke-PanicCompile -File "tests/panic/user_program_handler_asm.mtm" `
        -CliArgs @("-S", "-c", $upAsm, "--target=x64-freestanding", "--user-program")
    $upText = if (Test-Path -LiteralPath $upAsm) { [System.IO.File]::ReadAllText($upAsm) } else { "" }
    Remove-PathSafe -Path $upAsm
    $upRdi = ([regex]::Matches($upText, 'mov rdi, 101\b')).Count
    $upEax = ([regex]::Matches($upText, 'mov eax, 1\b')).Count
    $upOk = ($up.Exit -eq 0) -and ($upRdi -ge 2) -and ($upEax -ge 2)
    Add-PanicCheck -Result $result -Name "panic/user_program_handler_asm" -Type "asm_contains" `
        -Expected "mov rdi, 101 >= 2; mov eax, 1 >= 2" `
        -Actual "exit=$($up.Exit); rdi101=$upRdi; eax1=$upEax" -Ok $upOk `
        -Command $up.Command -Output $up.Output
}

# 15. 诊断位置：允许 L2 的可选列号。期望行号取自对应源文件（第二个处理器声明行 / panic 调用行）。
$posChecks = @(
    @{
        File = "tests/panic/err_duplicate.mtm"; Args = @(); Tag = "duplicate"
        Pattern = 'err_duplicate\.mtm:7(?::\d+)?: error: duplicate #\[panic_handler\] function'
    }
    @{
        File = "tests/panic/err_freestanding_missing.mtm"; Args = @("--target=x64-freestanding"); Tag = "freestanding-missing"
        Pattern = 'err_freestanding_missing\.mtm:3(?::\d+)?: error: freestanding target requires a #\[panic_handler\] function'
    }
    @{
        File = "tests/panic/err_8086_panic.mtm"; Args = @("--target=8086-rom"); Tag = "8086-panic"
        Pattern = 'err_8086_panic\.mtm:3(?::\d+)?: error: panic is not supported on the 8086-rom target'
    }
)
$posFails = @()
$posOutputs = @()
$posCommand = ""
foreach ($pc in $posChecks) {
    $posExe = Join-Path $result.WorkDir ("panic_pos_" + $pc.Tag + ".exe")
    $res = Invoke-PanicCompile -File $pc.File -CliArgs (@("-o", $posExe) + $pc.Args)
    $posCommand = $res.Command
    $posOutputs += "[$($pc.Tag)] $($res.Output.Trim())"
    if ($res.Exit -eq 0 -or -not ($res.Output -match $pc.Pattern)) {
        $posFails += "$($pc.Tag): expected /$($pc.Pattern)/"
    }
    Remove-PathSafe -Path $posExe
}
Add-PanicCheck -Result $result -Name "panic/diag_positions" -Type "diag_position" `
    -Expected "3 diagnostics carry file:line" `
    -Actual $(if ($posFails.Count -eq 0) { "all 3 matched" } else { $posFails -join '; ' }) `
    -Ok ($posFails.Count -eq 0) -Command $posCommand -Output ($posOutputs -join "`n")

# 16. TC-0173 / BUG-070：manifest 多单元包，处理器在非入口单元，入口单元的 panic 应调用它。
# 必须用自定义检查：运行器原生用例总带位置参数，而 --manifest 与位置参数并存时驱动只校验清单、
# 仍按单文件流程编译那个位置参数（tests/multimod 的 pkg_ok 因此也是自定义检查）。
$pkgExe = Join-Path $result.WorkDir "panic_pkg_handler.exe"
$pkgOut = (& $Compiler --manifest tests/panic/pkg_handler/matum.toml -o $pkgExe 2>&1 | Out-String).Trim()
$pkgCompExit = $LASTEXITCODE
$pkgActual = ""
$pkgRunExit = -1
if ($pkgCompExit -eq 0 -and (Test-Path -LiteralPath $pkgExe)) {
    $pkgActual = ((& $pkgExe 2>&1 | Out-String) -replace "`r`n", "`n").Trim()
    $pkgRunExit = $LASTEXITCODE
}
$pkgOk = ($pkgCompExit -eq 0) -and ($pkgRunExit -eq 101) -and ($pkgActual -eq "go`nhandler:`npkg")
Add-PanicCheck -Result $result -Name "panic/pkg_handler" -Type "run" `
    -Expected "go`nhandler:`npkg (exit 101)" `
    -Actual "compile_exit=$pkgCompExit; exit=$pkgRunExit; output=$pkgActual" -Ok $pkgOk `
    -Command "$Compiler --manifest tests/panic/pkg_handler/matum.toml -o <workdir>/panic_pkg_handler.exe" `
    -Output $pkgOut
Remove-PathSafe -Path $pkgExe

return $result
