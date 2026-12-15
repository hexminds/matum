# tests/compiler_pkg/test.ps1 — TC-0051: T-17 Phase 2 compiler/ package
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

$Manifest = Join-Path $RootDir "compiler\matum.toml"
$OutExe   = Join-Path $RootDir "build\compiler_pkg_test.exe"
$BadInput = Join-Path $RootDir "build\compiler_pkg_bad.mtm"
$BadSyntax = Join-Path $RootDir "build\compiler_pkg_bad_syntax.mtm"

$Category = "Self-Hosted Compiler Package (Phase 2)"
$result = @{
    Total   = 0
    Passed  = 0
    Failed  = 0
    Results = @()
}

function Add-Check($name, $type, $expect, $actual, $passed, $cmd) {
    if ($passed) {
        $result.Passed++
        Write-Host "  $name ... PASS" -ForegroundColor Green
    } else {
        $result.Failed++
        Write-Host "  $name ... FAIL ($actual)" -ForegroundColor Red
    }
    $result.Total++
    $result.Results = @($result.Results) + @(@{
        Name           = $name
        Type           = $type
        Expected       = $expect
        Actual         = $actual
        Status         = if ($passed) { "PASS" } else { "FAIL" }
        Duration       = 0
        Source         = ""
        CompileCommand = $cmd
        RunCommand     = ""
        Input          = ""
        CompileOutput  = ""
        Tokens         = ""
        Ast            = ""
        Ir             = ""
    })
}

Write-Host "`n--- $Category ---" -ForegroundColor Cyan

# 1. Compile compiler/ package
$buildOut = (& $Compiler --manifest $Manifest -o $OutExe 2>&1 | Out-String).Trim()
$buildOk = ($LASTEXITCODE -eq 0) -and (Test-Path $OutExe)
Add-Check "compiler_pkg/build_pkg" "run" "exit=0" "exit=$LASTEXITCODE $buildOut" $buildOk "$Compiler --manifest compiler/matum.toml -o $OutExe"

if ($buildOk) {
    # 2. Parse HelloWorld.mtm
    $helloOut = (& $OutExe (Join-Path $RootDir "tests\basics\HelloWorld.mtm") 2>&1 | Out-String).Trim() -replace "`r`n", "`n"
    $expectHello = "17`n9`n1`n1"
    Add-Check "compiler_pkg/parse_hello" "run" $expectHello $helloOut ($LASTEXITCODE -eq 0 -and $helloOut -eq $expectHello) "$OutExe tests/basics/HelloWorld.mtm"

    # 3. Parse compiler/src/main.mtm (tests dynamic TokenList & AstPool realloc > 256)
    $selfOut = (& $OutExe (Join-Path $RootDir "compiler\src\main.mtm") 2>&1 | Out-String).Trim() -replace "`r`n", "`n"
    $lines = $selfOut -split "`n"
    $tokCount = 0
    $astCount = 0
    if ($lines.Count -ge 2) {
        [void][int]::TryParse($lines[0], [ref]$tokCount)
        [void][int]::TryParse($lines[1], [ref]$astCount)
    }
    Add-Check "compiler_pkg/parse_self_realloc" "run" ">256 tokens & AST nodes" $selfOut ($LASTEXITCODE -eq 0 -and $tokCount -gt 256 -and $astCount -gt 256) "$OutExe compiler/src/main.mtm"

    # 4. Lex unterminated string error
    Set-Content -Path $BadInput -Value 'let s: String = "unterminated;' -Encoding UTF8
    $badOut = (& $OutExe $BadInput 2>&1 | Out-String).Trim()
    $badOk = ($LASTEXITCODE -ne 0) -and ($badOut -match "(?s)error:1\s*:17\s*: unterminated string literal")
    Add-Check "compiler_pkg/lex_err_string" "run" "unterminated string literal" $badOut $badOk "$OutExe $BadInput"
    Remove-Item -Force -ErrorAction SilentlyContinue $BadInput

    # 5. Parse syntax error
    Set-Content -Path $BadSyntax -Value 'function broken(: i32 { return 0; }' -Encoding UTF8
    $synOut = (& $OutExe $BadSyntax 2>&1 | Out-String).Trim()
    $synOk = ($LASTEXITCODE -ne 0) -and ($synOut -match "(?s)error:1\s*:\d+\s*: expected parameter name")
    Add-Check "compiler_pkg/parse_err_syntax" "run" "expected parameter name" $synOut $synOk "$OutExe $BadSyntax"
    Remove-Item -Force -ErrorAction SilentlyContinue $BadSyntax
} else {
    Add-Check "compiler_pkg/parse_hello" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/parse_self_realloc" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/lex_err_string" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/parse_err_syntax" "run" "ok" "skipped" $false ""
}

return $result
