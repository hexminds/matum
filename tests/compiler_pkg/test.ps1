# tests/compiler_pkg/test.ps1 — TC-0052: T-17 Phase 2 compiler/ package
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

$Manifest  = Join-Path $RootDir "compiler\matum.toml"
$OutExe    = Join-Path $RootDir "build\compiler_pkg_test.exe"
$BadInput  = Join-Path $RootDir "build\compiler_pkg_bad.mtm"
$BadSyntax = Join-Path $RootDir "build\compiler_pkg_bad_syntax.mtm"

$TatumExe = $env:MATUM_TATUM
if (-not $TatumExe) {
    $cand = Join-Path (Split-Path -Parent $RootDir) "tatum\build-release\bin\Release\tatum.exe"
    if (Test-Path $cand) { $TatumExe = $cand }
    else { $TatumExe = "tatum" }
}
$TatumLinkExe = $env:MATUM_TATUM_LINK
if (-not $TatumLinkExe) {
    $cand = Join-Path (Split-Path -Parent $RootDir) "tatum\build-release\bin\Release\tatum-link.exe"
    if (Test-Path $cand) { $TatumLinkExe = $cand }
    else { $TatumLinkExe = "tatum-link" }
}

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

function Compile-And-Run-With-Self($name, $srcFile, $expectOut) {
    $asmPath = Join-Path $RootDir "build\_cp_$($name -replace '[^a-zA-Z0-9_]', '_').asm"
    $objPath = Join-Path $RootDir "build\_cp_$($name -replace '[^a-zA-Z0-9_]', '_').obj"
    $exePath = Join-Path $RootDir "build\_cp_$($name -replace '[^a-zA-Z0-9_]', '_').exe"

    $sOut = (& $OutExe $srcFile -S $asmPath 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $asmPath)) {
        Add-Check $name "run" $expectOut "self -S failed ($LASTEXITCODE): $sOut" $false "$OutExe $srcFile -S $asmPath"
        return
    }
    $aOut = (& $TatumExe --syntax=masm -f win64 -o $objPath $asmPath 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $objPath)) {
        Add-Check $name "run" $expectOut "tatum failed ($LASTEXITCODE): $aOut" $false "$TatumExe"
        return
    }
    $libArgs = @()
    if ($env:LIB) {
        foreach ($d in ($env:LIB -split ';')) {
            if ($d) { $libArgs += @("-L", $d) }
        }
    }
    $lOut = (& $TatumLinkExe --image-base 0x400000 -e matum_start --subsystem console -o $exePath $objPath @libArgs -l kernel32 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $exePath)) {
        Add-Check $name "run" $expectOut "tatum-link failed ($LASTEXITCODE): $lOut" $false "$TatumLinkExe"
        return
    }
    $rOut = (& $exePath 2>&1 | Out-String).Trim() -replace "`r`n", "`n"
    Add-Check $name "run" $expectOut $rOut ($LASTEXITCODE -eq 0 -and $rOut -eq $expectOut) $exePath
    Remove-Item -Force -ErrorAction SilentlyContinue $asmPath, $objPath, $exePath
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
    $synOk = ($LASTEXITCODE -ne 0) -and ($synOut -match "(?s)error:1\s*:\d+\s*: expected type parameter name")
    Add-Check "compiler_pkg/parse_err_syntax" "run" "expected type parameter name" $synOut $synOk "$OutExe $BadSyntax"
    Remove-Item -Force -ErrorAction SilentlyContinue $BadSyntax

    # 6. End-to-end compile & run HelloWorld.mtm via compiler_mtm -S + tatum + tatum-link
    Compile-And-Run-With-Self "compiler_pkg/compile_run_hello" (Join-Path $RootDir "tests\basics\HelloWorld.mtm") "Hello, World!"

    # 7. End-to-end compile & run fib + control flow
    $fibSrc = Join-Path $RootDir "build\_cp_fib_src.mtm"
    $fibCode = @'
function fib(n: i32): i32 {
    if (n <= 1) { return n; }
    return fib(n - 1) + fib(n - 2);
}

function main(): i32 {
    println(fib(7));
    let i: i32 = 0;
    let sum: i32 = 0;
    while (i < 10) {
        i = i + 1;
        if (i == 3) { continue; }
        if (i == 6) { break; }
        sum = sum + i;
    }
    println(sum);
    if (sum == 10) {
        println(0);
    } elseif (sum == 12) {
        println(99);
    } else {
        println(1);
    }
    return 0;
}
'@
    Set-Content -Path $fibSrc -Value $fibCode -Encoding UTF8
    Compile-And-Run-With-Self "compiler_pkg/compile_run_fib" $fibSrc "13`n12`n99"
    Remove-Item -Force -ErrorAction SilentlyContinue $fibSrc

    # 8. End-to-end compile & run structs, pointers, arrays, globals, extern malloc/free, and LIFO defer
    $sysSrc = Join-Path $RootDir "build\_cp_sys_src.mtm"
    $sysCode = @'
extern function malloc(size: usize): pointer(byte);
extern function free(p: pointer(byte)): void;

let g_acc: i32 = 10;

struct Pair {
    x: i32;
    y: i32;
}

function add_global(v: i32): void {
    g_acc = g_acc + v;
}

function mutate_pair(p: pointer(Pair), dx: i32): i32 {
    defer add_global(5);
    p.x = p.x + dx;
    return p.x + p.y;
}

unsafe function main(): i32 {
    let pr: Pair;
    pr.x = 3;
    pr.y = 4;
    println(mutate_pair(address(pr), 7));
    println(g_acc);

    let arr: i32[3];
    arr[0] = 20;
    arr[1] = 30;
    let p_elem: pointer(i32) = address(arr[0]);
    dereference(p_elem + 1) = 42;
    println(arr[1]);

    let heap_p: pointer(i32) = cast(pointer(i32), malloc(8));
    defer free(cast(pointer(byte), heap_p));
    dereference(heap_p) = 77;
    println(dereference(heap_p));

    let k: i32 = 0;
    while (k < 3) {
        defer println(88);
        if (k == 1) { break; }
        k = k + 1;
    }
    return 0;
}
'@
    Set-Content -Path $sysSrc -Value $sysCode -Encoding UTF8
    Compile-And-Run-With-Self "compiler_pkg/compile_run_sys" $sysSrc "14`n15`n42`n77`n88`n88"
    Remove-Item -Force -ErrorAction SilentlyContinue $sysSrc

    # 9. End-to-end compile & run >4 args Win64 ABI, size_of/align_of, and String ops
    $abiSrc = Join-Path $RootDir "build\_cp_abi_src.mtm"
    $abiCode = @'
struct Box {
    tag: byte;
    val: i64;
    flag: i32;
}

function sum7(a: i32, b: i32, c: i32, d: i32, e: i32, f: i32, g: i32): i32 {
    return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7;
}

function main(): i32 {
    println(size_of(Box));
    println(align_of(Box));
    println(sum7(1, 2, 3, 4, 5, 6, 7));
    let s: String = "Matum";
    println(str_len(s));
    println(str_byte_at(s, 0));
    println(str_byte_at(s, 4));
    return 0;
}
'@
    Set-Content -Path $abiSrc -Value $abiCode -Encoding UTF8
    Compile-And-Run-With-Self "compiler_pkg/compile_run_abi" $abiSrc "24`n8`n140`n5`n77`n109"
    Remove-Item -Force -ErrorAction SilentlyContinue $abiSrc

    # 10. Build compiler/ package under MATUM_TOOLCHAIN=tatum
    $tatumPkgExe = Join-Path $RootDir "build\_cp_tatum_pkg.exe"
    $oldTc = $env:MATUM_TOOLCHAIN
    $env:MATUM_TOOLCHAIN = "tatum"
    $tbOut = (& $Compiler --manifest $Manifest -o $tatumPkgExe 2>&1 | Out-String).Trim()
    if ($null -eq $oldTc) { Remove-Item Env:\MATUM_TOOLCHAIN -ErrorAction SilentlyContinue } else { $env:MATUM_TOOLCHAIN = $oldTc }
    $tbOk = ($LASTEXITCODE -eq 0) -and (Test-Path $tatumPkgExe)
    Add-Check "compiler_pkg/build_pkg_tatum" "run" "exit=0" "exit=$LASTEXITCODE $tbOut" $tbOk "MATUM_TOOLCHAIN=tatum $Compiler --manifest compiler/matum.toml"

    # 11. Direct -o single-command compilation with tatum + tatum-link
    $dirHelloExe = Join-Path $RootDir "build\_cp_direct_hello.exe"
    $dhComp = (& $OutExe (Join-Path $RootDir "tests\basics\HelloWorld.mtm") -o $dirHelloExe 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -eq 0 -and (Test-Path $dirHelloExe)) {
        $dhOut = (& $dirHelloExe 2>&1 | Out-String).Trim() -replace "`r`n", "`n"
        Add-Check "compiler_pkg/direct_o_hello" "run" "Hello, World!" $dhOut ($LASTEXITCODE -eq 0 -and $dhOut -eq "Hello, World!") "$OutExe HelloWorld.mtm -o $dirHelloExe"
    } else {
        Add-Check "compiler_pkg/direct_o_hello" "run" "Hello, World!" "compile failed: $dhComp" $false "$OutExe HelloWorld.mtm -o $dirHelloExe"
    }
    Remove-Item -Force -ErrorAction SilentlyContinue $dirHelloExe, "$dirHelloExe.asm", "$dirHelloExe.obj", $tatumPkgExe

    # 12. Multi-file separate .obj compilation & linking via compiler_mtm
    $libSrc = Join-Path $RootDir "build\_cp_multi_lib.mtm"
    $appSrc = Join-Path $RootDir "build\_cp_multi_app.mtm"
    $multiExe = Join-Path $RootDir "build\_cp_multi.exe"
    Set-Content -Path $libSrc -Value "public function mul_add(a: i32, b: i32, c: i32): i32 { return a * b + c; }" -Encoding UTF8
    Set-Content -Path $appSrc -Value "function main(): i32 { println(mul_add(6, 7, 5)); return 0; }" -Encoding UTF8
    $mComp = (& $OutExe $libSrc $appSrc -o $multiExe 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -eq 0 -and (Test-Path $multiExe)) {
        $mOut = (& $multiExe 2>&1 | Out-String).Trim() -replace "`r`n", "`n"
        Add-Check "compiler_pkg/multifile_link" "run" "47" $mOut ($LASTEXITCODE -eq 0 -and $mOut -eq "47") "$OutExe _cp_multi_lib.mtm _cp_multi_app.mtm -o $multiExe"
    } else {
        Add-Check "compiler_pkg/multifile_link" "run" "47" "compile failed: $mComp" $false "$OutExe _cp_multi_lib.mtm _cp_multi_app.mtm -o $multiExe"
    }
    Remove-Item -Force -ErrorAction SilentlyContinue $libSrc, $appSrc, $multiExe, "${multiExe}_0.asm", "${multiExe}_0.obj", "${multiExe}_1.asm", "${multiExe}_1.obj"

    # 13. L2 multi-module self-compilation & fixed point (Stage1 -> Stage2 -> Stage3)
    $selfModules = @(
        (Join-Path $RootDir "src\lib\sys.mtm"),
        (Join-Path $RootDir "compiler\src\diag.mtm"),
        (Join-Path $RootDir "compiler\src\tokens.mtm"),
        (Join-Path $RootDir "compiler\src\lexer.mtm"),
        (Join-Path $RootDir "compiler\src\ast.mtm"),
        (Join-Path $RootDir "compiler\src\parser.mtm"),
        (Join-Path $RootDir "compiler\src\codegen_x64.mtm"),
        (Join-Path $RootDir "compiler\src\pkg_meta.mtm"),
        (Join-Path $RootDir "compiler\src\pkg_verify.mtm"),
        (Join-Path $RootDir "compiler\src\pkg_fetch.mtm"),
        (Join-Path $RootDir "compiler\src\backend_8086.mtm"),
        (Join-Path $RootDir "compiler\src\main.mtm")
    )
    $s2Exe = Join-Path $RootDir "build\_cp_stage2.exe"
    $s3Exe = Join-Path $RootDir "build\_cp_stage3.exe"
    $s3Hello = Join-Path $RootDir "build\_cp_s3_hello.exe"
    $s2Out = (& $OutExe @selfModules -o $s2Exe 2>&1 | Out-String).Trim()
    $fpOk = ($LASTEXITCODE -eq 0) -and (Test-Path $s2Exe)
    $fpMsg = "s2=$s2Out"
    if ($fpOk) {
        $s3Out = (& $s2Exe @selfModules -o $s3Exe 2>&1 | Out-String).Trim()
        $fpOk = ($LASTEXITCODE -eq 0) -and (Test-Path $s3Exe)
        $fpMsg = "s3=$s3Out"
    }
    if ($fpOk) {
        for ($mi = 0; $mi -lt $selfModules.Count; $mi++) {
            $h2 = (Get-FileHash "${s2Exe}_$mi.asm" -Algorithm SHA256).Hash
            $h3 = (Get-FileHash "${s3Exe}_$mi.asm" -Algorithm SHA256).Hash
            if ($h2 -ne $h3) {
                $fpOk = $false
                $fpMsg = "asm mismatch on module $mi ($h2 != $h3)"
                break
            }
        }
    }
    if ($fpOk) {
        $hComp = (& $s3Exe (Join-Path $RootDir "tests\basics\HelloWorld.mtm") -o $s3Hello 2>&1 | Out-String).Trim()
        if ($LASTEXITCODE -eq 0 -and (Test-Path $s3Hello)) {
            $hRun = (& $s3Hello 2>&1 | Out-String).Trim() -replace "`r`n", "`n"
            $fpOk = ($LASTEXITCODE -eq 0 -and $hRun -eq "Hello, World!")
            $fpMsg = $hRun
        } else {
            $fpOk = $false
            $fpMsg = "s3 HelloWorld failed: $hComp"
        }
    }
    Add-Check "compiler_pkg/self_compile_fixed_point" "run" "Hello, World!" $fpMsg $fpOk "Stage1 -> Stage2 -> Stage3 ($($selfModules.Count) modules)"
    for ($mi = 0; $mi -lt $selfModules.Count; $mi++) {
        Remove-Item -Force -ErrorAction SilentlyContinue "${s2Exe}_$mi.asm", "${s2Exe}_$mi.obj", "${s3Exe}_$mi.asm", "${s3Exe}_$mi.obj"
    }
    Remove-Item -Force -ErrorAction SilentlyContinue $s2Exe, $s3Exe, $s3Hello, "$s3Hello.asm", "$s3Hello.obj"

    # 14. Modern Matum features compiled by compiler_mtm: enum, #[layout], #[must_use], static_assert, radix literals
    $modSrc = Join-Path $RootDir "build\_cp_modern_src.mtm"
    $modCode = @'
enum Mode {
    Idle = 1,
    Run,
    Halt = 0x10
}

#[layout(packed)]
struct PackedHdr {
    tag: byte;
    val: i64;
}

#[layout(auto)]
struct AutoBox {
    a: byte;
    b: i64;
    c: byte;
}

static_assert(size_of(PackedHdr) == 9);
static_assert(size_of(AutoBox) == 16);
static_assert(Mode::Run == 2 && Mode::Halt == 16);

#[must_use("check status")]
function check_ok(x: i32): i32 {
    return x + Mode::Run;
}

function main(): i32 {
    static_assert(align_of(PackedHdr) == 1);
    let _ = check_ok(0);
    println(check_ok(0b1010_0101));
    println(0xFF_00 + 0o10);
    println(size_of(PackedHdr));
    println(size_of(AutoBox));
    return 0;
}
'@
    Set-Content -Path $modSrc -Value $modCode -Encoding UTF8
    Compile-And-Run-With-Self "compiler_pkg/compile_run_modern" $modSrc "167`n65288`n9`n16"
    Remove-Item -Force -ErrorAction SilentlyContinue $modSrc

    # 15. #[must_use] compile error in compiler_mtm
    $errMuSrc = Join-Path $RootDir "build\_cp_err_mu.mtm"
    Set-Content -Path $errMuSrc -Value "#[must_use]`nfunction f(): i32 { return 1; }`nfunction main(): void { f(); }" -Encoding UTF8
    $muOut = (& $OutExe $errMuSrc -S (Join-Path $RootDir "build\_cp_err_mu.asm") 2>&1 | Out-String).Trim()
    Add-Check "compiler_pkg/err_must_use" "run" "unused return value of must_use" $muOut ($LASTEXITCODE -ne 0 -and $muOut -match "unused return value of must_use") "$OutExe _cp_err_mu.mtm"
    Remove-Item -Force -ErrorAction SilentlyContinue $errMuSrc, (Join-Path $RootDir "build\_cp_err_mu.asm")

    # 16. static_assert failure in compiler_mtm
    $errSaSrc = Join-Path $RootDir "build\_cp_err_sa.mtm"
    Set-Content -Path $errSaSrc -Value "static_assert(1 + 2 == 4);`nfunction main(): i32 { return 0; }" -Encoding UTF8
    $saOut = (& $OutExe $errSaSrc -S (Join-Path $RootDir "build\_cp_err_sa.asm") 2>&1 | Out-String).Trim()
    Add-Check "compiler_pkg/err_static_assert" "run" "static assertion failed" $saOut ($LASTEXITCODE -ne 0 -and $saOut -match "static assertion failed") "$OutExe _cp_err_sa.mtm"
    Remove-Item -Force -ErrorAction SilentlyContinue $errSaSrc, (Join-Path $RootDir "build\_cp_err_sa.asm")

    # 17. Native --manifest compiler/matum.toml self-build (Stage1 -> Stage2 -> Stage3)
    $m2Exe = Join-Path $RootDir "build\_cp_man_s2.exe"
    $m3Exe = Join-Path $RootDir "build\_cp_man_s3.exe"
    $m3Hello = Join-Path $RootDir "build\_cp_man_s3_hello.exe"
    $m2Out = (& $OutExe --manifest $Manifest -o $m2Exe 2>&1 | Out-String).Trim()
    $mOk = ($LASTEXITCODE -eq 0) -and (Test-Path $m2Exe)
    $mMsg = "s2=$m2Out"
    if ($mOk) {
        $m3Out = (& $m2Exe --manifest $Manifest -o $m3Exe 2>&1 | Out-String).Trim()
        $mOk = ($LASTEXITCODE -eq 0) -and (Test-Path $m3Exe)
        $mMsg = "s3=$m3Out"
    }
    if ($mOk) {
        for ($mi = 0; $mi -lt $selfModules.Count; $mi++) {
            $h2 = (Get-FileHash "${m2Exe}_$mi.asm" -Algorithm SHA256).Hash
            $h3 = (Get-FileHash "${m3Exe}_$mi.asm" -Algorithm SHA256).Hash
            if ($h2 -ne $h3) {
                $mOk = $false
                $mMsg = "manifest asm mismatch on module $mi"
                break
            }
        }
    }
    if ($mOk) {
        $mhComp = (& $m3Exe (Join-Path $RootDir "tests\basics\HelloWorld.mtm") -o $m3Hello 2>&1 | Out-String).Trim()
        if ($LASTEXITCODE -eq 0 -and (Test-Path $m3Hello)) {
            $mhRun = (& $m3Hello 2>&1 | Out-String).Trim() -replace "`r`n", "`n"
            $mOk = ($LASTEXITCODE -eq 0 -and $mhRun -eq "Hello, World!")
            $mMsg = $mhRun
        } else {
            $mOk = $false
            $mMsg = "s3 HelloWorld failed: $mhComp"
        }
    }
    Add-Check "compiler_pkg/manifest_self_build" "run" "Hello, World!" $mMsg $mOk "--manifest compiler/matum.toml (Stage1->Stage2->Stage3)"
    for ($mi = 0; $mi -lt $selfModules.Count; $mi++) {
        Remove-Item -Force -ErrorAction SilentlyContinue "${m2Exe}_$mi.asm", "${m2Exe}_$mi.obj", "${m3Exe}_$mi.asm", "${m3Exe}_$mi.obj"
    }
    Remove-Item -Force -ErrorAction SilentlyContinue $m2Exe, $m3Exe, $m3Hello, "$m3Hello.asm", "$m3Hello.obj"

    # 18. --ast dump support
    $helloSrc = Join-Path $RootDir "tests\basics\HelloWorld.mtm"
    $astOut = (& $OutExe --ast $helloSrc 2>&1 | Out-String)
    $astOk = ($LASTEXITCODE -eq 0) -and ($astOut -match "=== AST ===") -and ($astOut -match "PROGRAM") -and ($astOut -match "FUNC_DEF")
    Add-Check "compiler_pkg/dump_ast" "run" "=== AST ===" $astOut.Trim() $astOk "--ast dump"

    # 19. --help & unknown option
    $helpOut = (& $OutExe --help 2>&1 | Out-String)
    $helpOk = ($LASTEXITCODE -eq 0) -and ($helpOut -match "Usage:") -and ($helpOut -match "--manifest") -and ($helpOut -match "--fetch")
    Add-Check "compiler_pkg/cli_help" "run" "Usage:" $helpOut.Trim() $helpOk "--help"

    $unkOut = (& $OutExe --bogus-flag 2>&1 | Out-String)
    $unkOk = ($LASTEXITCODE -ne 0) -and ($unkOut -match "unknown option: --bogus-flag")
    Add-Check "compiler_pkg/cli_unknown_opt" "compile_error" "unknown option: --bogus-flag" $unkOut.Trim() $unkOk "--bogus-flag"
} else {
    Add-Check "compiler_pkg/parse_hello" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/parse_self_realloc" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/lex_err_string" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/parse_err_syntax" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/compile_run_hello" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/compile_run_fib" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/compile_run_sys" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/compile_run_abi" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/build_pkg_tatum" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/direct_o_hello" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/multifile_link" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/self_compile_fixed_point" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/compile_run_modern" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/err_must_use" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/err_static_assert" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/manifest_self_build" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/dump_ast" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/cli_help" "run" "ok" "skipped" $false ""
    Add-Check "compiler_pkg/cli_unknown_opt" "compile_error" "unknown option:" "skipped" $false ""
}

return $result
