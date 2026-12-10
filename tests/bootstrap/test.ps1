# tests/bootstrap/test.ps1 - Bootstrapping tests (self-hosting compiler)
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

$TestCases = @(
    @{
        Name     = "bootstrap/bootstrap_test"
        File     = "tests/bootstrap/bootstrap_test.mtm"
        Type     = "run"
        ExpectOutput = "10 / 10`nALL TESTS PASSED"
    }
    @{
        Name     = "bootstrap/stage1_int_literals"
        File     = "tests/bootstrap/stage1_int_literals.mtm"
        Type     = "run"
        ExpectOutput = "42`n255`n255`n15`n511`n10`n3`n1000000`n31`n63`n170`n2147483647`n69`n99"
    }
    @{
        Name     = "bootstrap/stage1_err_hex_empty"
        File     = "tests/bootstrap/stage1_err_hex_empty.mtm"
        Type     = "compile_error"
        ExpectErrors = "stage1_err_hex_empty.mtm:3:18: error: invalid hexadecimal literal"
    }
    @{
        Name     = "bootstrap/stage1_err_hex_alpha"
        File     = "tests/bootstrap/stage1_err_hex_alpha.mtm"
        Type     = "compile_error"
        ExpectErrors = "stage1_err_hex_alpha.mtm:3:18: error: invalid hexadecimal literal"
    }
    @{
        Name     = "bootstrap/stage1_err_bin_digit"
        File     = "tests/bootstrap/stage1_err_bin_digit.mtm"
        Type     = "compile_error"
        ExpectErrors = "stage1_err_bin_digit.mtm:3:18: error: invalid binary literal"
    }
    @{
        Name     = "bootstrap/stage1_err_oct_digit"
        File     = "tests/bootstrap/stage1_err_oct_digit.mtm"
        Type     = "compile_error"
        ExpectErrors = "stage1_err_oct_digit.mtm:3:18: error: invalid octal literal"
    }
    @{
        Name     = "bootstrap/stage1_err_sep_double"
        File     = "tests/bootstrap/stage1_err_sep_double.mtm"
        Type     = "compile_error"
        ExpectErrors = "stage1_err_sep_double.mtm:3:18: error: invalid integer literal"
    }
    @{
        Name     = "bootstrap/stage1_err_hex_lead_sep"
        File     = "tests/bootstrap/stage1_err_hex_lead_sep.mtm"
        Type     = "compile_error"
        ExpectErrors = "stage1_err_hex_lead_sep.mtm:3:18: error: invalid hexadecimal literal"
    }
    @{
        Name     = "bootstrap/stage1_err_hex_trail_sep"
        File     = "tests/bootstrap/stage1_err_hex_trail_sep.mtm"
        Type     = "compile_error"
        ExpectErrors = "stage1_err_hex_trail_sep.mtm:3:18: error: invalid hexadecimal literal"
    }
    @{
        Name     = "bootstrap/stage1_err_neg_prefixed"
        File     = "tests/bootstrap/stage1_err_neg_prefixed.mtm"
        Type     = "compile_error"
        ExpectErrors = "stage1_err_neg_prefixed.mtm:3: error: '-' cannot prefix a hexadecimal, octal or binary literal"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Bootstrap"

# ------------------------------------------------------------
# stage1 pass: when bootstrap\stage1.exe exists (after .\bootstrap.ps1),
# verify the self-hosted compiler accepts the same literal syntax and
# rejects invalid forms with the same diagnostics.
# stage1 has no -o option and never exits non-zero, so it is driven
# directly instead of through Invoke-TestCases.
# ------------------------------------------------------------
$stage1 = Join-Path $RootDir "bootstrap\stage1.exe"
$extra = @()
$s1Passed = 0
$s1Failed = 0

function Add-Stage1Result {
    param($Name, $Type, $Expected, $Actual, $Ok, $Cmd, $File)
    $script:s1Passed += [int]$Ok
    $script:s1Failed += [int](-not $Ok)
    $src = ""
    if ($File) {
        $p = Join-Path $RootDir $File
        if (Test-Path $p) { $src = [System.IO.File]::ReadAllText($p, [System.Text.Encoding]::UTF8) }
    }
    $script:extra += @{
        Name = $Name; Type = $Type; Expected = $Expected; Actual = $Actual
        Status = if ($Ok) { "PASS" } else { "FAIL" }; Duration = 0
        Source = $src; CompileCommand = $Cmd; RunCommand = ""; Input = ""
        CompileOutput = $Actual
        # stage1 由自托管编译器驱动，不经过 matumc 的中间表示输出
        Tokens = ""; Ast = ""; Ir = ""
    }
    Write-Host "  $Name ... " -ForegroundColor White -NoNewline
    if ($Ok) { Write-Host "PASS" -ForegroundColor Green } else { Write-Host "FAIL" -ForegroundColor Red }
}

if (Test-Path $stage1) {
    Write-Host ""
    Write-Host "--- Bootstrap (stage1) ---" -ForegroundColor Magenta

    # Reuse the per-run work directory created by Invoke-TestCases
    # (tests/_test_tmp/<category>-<pid>/) so this stage1 pass stays isolated
    # from other suites running in parallel.
    $tmp = $result.WorkDir
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null

    # 1) normal path: stage1 compiles literal fixtures; check emitted MASM text
    $asmCases = @(
        @{
            Name = "bootstrap/stage1_int_literals (stage1 asm)"
            File = "tests/bootstrap/stage1_int_literals.mtm"
            Patterns = @("mov eax, 255", "mov eax, 15", "mov eax, 511",
                         "mov eax, 1000000", "mov eax, 31", "mov eax, 63",
                         "mov eax, 170", "mov eax, 2147483647",
                         "DWORD 42", "DWORD 8 DUP (?)")
        }
        @{
            Name = "bootstrap/stage1_int_wrap (stage1 asm)"
            File = "tests/bootstrap/stage1_int_wrap.mtm"
            Patterns = @("mov eax, -2147483648", "mov eax, -1")
        }
        @{
            Name = "bootstrap/stage1_scope_fields (stage1 asm)"
            File = "tests/bootstrap/stage1_scope_fields.mtm"
            Patterns = @("mov eax, 42", "mov eax, 99", "mov dword ptr [rdx], eax")
        }
    )
    foreach ($c in $asmCases) {
        $work = Join-Path $tmp (([IO.Path]::GetFileNameWithoutExtension($c.File)) + "_s1.mtm")
        Copy-Item -LiteralPath (Join-Path $RootDir $c.File) -Destination $work -Force
        $asm = [IO.Path]::ChangeExtension($work, ".asm")
        Remove-PathSafe -Path $asm
        $out = (& $stage1 $work 2>&1 | Out-String).Trim()
        $asmText = ""
        if (Test-Path $asm) { $asmText = [System.IO.File]::ReadAllText($asm) }
        $missing = @($c.Patterns | Where-Object { $asmText -notmatch [regex]::Escape($_) })
        $ok = ($LASTEXITCODE -eq 0) -and ($missing.Count -eq 0)
        $actual = if ($ok) { "asm contains all expected immediates" }
                  elseif ($LASTEXITCODE -ne 0) { "stage1 exit=$LASTEXITCODE $out" }
                  else { "missing in asm: $($missing -join ', ')" }
        Add-Stage1Result $c.Name "asm" ($c.Patterns -join "; ") $actual $ok "stage1.exe $($c.File)" $c.File
        Remove-PathSafe -Path $asm
        Remove-PathSafe -Path $work
    }

    # 2) error path: stage1 must reject invalid literals with matching messages
    $errCases = @(
        @{ File = "tests/bootstrap/stage1_err_hex_empty.mtm"; Expect = "stage1_err_hex_empty_s1.mtm:3: error: invalid hexadecimal literal" }
        @{ File = "tests/bootstrap/stage1_err_hex_alpha.mtm"; Expect = "stage1_err_hex_alpha_s1.mtm:3: error: invalid hexadecimal literal" }
        @{ File = "tests/bootstrap/stage1_err_bin_digit.mtm"; Expect = "stage1_err_bin_digit_s1.mtm:3: error: invalid binary literal" }
        @{ File = "tests/bootstrap/stage1_err_oct_digit.mtm"; Expect = "stage1_err_oct_digit_s1.mtm:3: error: invalid octal literal" }
        @{ File = "tests/bootstrap/stage1_err_sep_double.mtm"; Expect = "stage1_err_sep_double_s1.mtm:3: error: invalid integer literal" }
        @{ File = "tests/bootstrap/stage1_err_hex_lead_sep.mtm"; Expect = "stage1_err_hex_lead_sep_s1.mtm:3: error: invalid hexadecimal literal" }
        @{ File = "tests/bootstrap/stage1_err_hex_trail_sep.mtm"; Expect = "stage1_err_hex_trail_sep_s1.mtm:3: error: invalid hexadecimal literal" }
        @{ File = "tests/bootstrap/stage1_err_neg_prefixed.mtm"; Expect = "stage1_err_neg_prefixed_s1.mtm:3: error: '-' cannot prefix a hexadecimal, octal or binary literal" }
        @{ File = "tests/bootstrap/stage1_undefined_ident.mtm"; Expect = "stage1_undefined_ident_s1.mtm:4: error: undefined symbol 'nosuch'" }
    )
    foreach ($c in $errCases) {
        $name = "bootstrap/" + [IO.Path]::GetFileNameWithoutExtension($c.File) + " (stage1)"
        $work = Join-Path $tmp (([IO.Path]::GetFileNameWithoutExtension($c.File)) + "_s1.mtm")
        Copy-Item -LiteralPath (Join-Path $RootDir $c.File) -Destination $work -Force
        $asm = [IO.Path]::ChangeExtension($work, ".asm")
        Remove-PathSafe -Path $asm
        $out = (& $stage1 $work 2>&1 | Out-String).Trim()
        $ok = $out -match [regex]::Escape($c.Expect)
        Add-Stage1Result $name "compile_error" $c.Expect $out $ok "stage1.exe $($c.File)" $c.File
        Remove-PathSafe -Path $asm
        Remove-PathSafe -Path $work
    }

    # 3) capacity limits: over-limit input must be reported, not silently truncated
    #    (TC-0016). 旧实现会写穿到相邻表：66000 个 `;` 会让产物里少一个函数而
    #    退出码仍是 0，所以这里同时断言"报了错"和"没留下半成品汇编"。
    $limitCases = @(
        @{ Kind = "tokens";  Expect = "error: too many tokens (limit 65536)" }
        @{ Kind = "locals";  Expect = "error: too many local variables (limit 512)" }
        @{ Kind = "globals"; Expect = "error: too many global variables (limit 256)" }
    )
    $genLimit = Join-Path $RootDir "tests\bootstrap\gen_limit_input.ps1"
    foreach ($c in $limitCases) {
        $name = "bootstrap/stage1_limit_" + $c.Kind
        $work = Join-Path $tmp ("limit_" + $c.Kind + ".mtm")
        & $genLimit -Kind $c.Kind -OutFile $work
        $asm = [IO.Path]::ChangeExtension($work, ".asm")
        Remove-PathSafe -Path $asm
        $out = (& $stage1 $work 2>&1 | Out-String).Trim()
        $exit = $LASTEXITCODE
        $asmLeft = Test-Path $asm
        $ok = ($out -match [regex]::Escape($c.Expect)) -and ($exit -ne 0) -and (-not $asmLeft)
        $actual = if ($ok) { "reported and aborted (exit=$exit, no asm)" }
                  elseif (-not $asmLeft -and $exit -eq 0) { "silent: exit=0, no diagnostic" }
                  elseif ($asmLeft -and -not ($out -match [regex]::Escape($c.Expect))) {
                      "silent truncation: exit=$exit, asm written ($([IO.Path]::GetFileName($asm)))" }
                  else { "exit=$exit asm=$asmLeft out=$out" }
        Add-Stage1Result $name "limit" $c.Expect $actual $ok "stage1.exe <generated $($c.Kind)>" ""
        Remove-PathSafe -Path $asm
        Remove-PathSafe -Path $work
    }
}

if (-not (Test-Path $stage1)) {
    # 让日志自证：本套件为什么只有 10 个用例，而不是靠人去翻 total 的差额。
    Write-Host ""
    Write-Host "  [skip] stage1 段未运行：bootstrap\stage1.exe 不存在（少 10 个用例）。" -ForegroundColor DarkYellow
    Write-Host "         先跑 .\bootstrap.ps1 -NoClean 再重跑全量。" -ForegroundColor DarkYellow
}

return @{
    Passed  = $result.Passed + $s1Passed
    Failed  = $result.Failed + $s1Failed
    Total   = $result.Total + $s1Passed + $s1Failed
    Results = @($result.Results) + $extra
}
