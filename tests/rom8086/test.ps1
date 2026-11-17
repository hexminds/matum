# tests/rom8086/test.ps1 - 16 位 8086 实模式 ROM 目标（ADR-0014 / TC-0018）
#
# 这个套件与其它套件不同：判定不在"程序输出对比"，而在"ROM 在模拟器里
# 真的跑到我们自己的代码"。因此它需要两个外部工具：
#   - NASM（`nasm -f bin`，出 flat 镜像）
#   - Bochs（执行镜像，端口 0xE9 作证据通道）
# 两者缺任一个，整段显式跳过并说明原因，不伪装成通过。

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

# ---- 外部工具定位 ----
function Find-Nasm {
    if ($env:MATUM_NASM -and (Test-Path $env:MATUM_NASM)) { return $env:MATUM_NASM }
    $cmd = Get-Command nasm -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    return $null
}

function Find-Bochs {
    if ($env:MATUM_BOCHS -and (Test-Path $env:MATUM_BOCHS)) { return $env:MATUM_BOCHS }
    $candidates = @(
        "C:\Program Files\Bochs-3.1\bochs.exe",
        "C:\Program Files (x86)\Bochs-3.1\bochs.exe"
    )
    foreach ($p in $candidates) { if (Test-Path $p) { return $p } }
    return $null
}

$Nasm  = Find-Nasm
$Bochs = Find-Bochs

if (-not $Nasm -or -not $Bochs) {
    $missing = @()
    if (-not $Nasm)  { $missing += "nasm（设 MATUM_NASM 或放进 PATH）" }
    if (-not $Bochs) { $missing += "bochs（设 MATUM_BOCHS 或装到 Program Files\Bochs-3.1）" }
    Write-Host "[skip] rom8086 套件需要外部工具，缺: $($missing -join '；')" -ForegroundColor Yellow
    Write-Host "       跳过不等于通过——8086 目标目前只有这一个套件守着。" -ForegroundColor Yellow
    return @{ Passed = 0; Failed = 0; Total = 0; Results = @() }
}

Write-Host "  nasm : $Nasm" -ForegroundColor DarkGray
Write-Host "  bochs: $Bochs" -ForegroundColor DarkGray

$WorkDir = New-TestWorkDir -RootDir $RootDir -Category "rom8086"

$passed = 0
$failed = 0
$results = @()

# ---- 用 Bochs 跑一个 ROM，返回标准输出文本 ----
function Invoke-Rom {
    param([string]$Bin, [string]$Tag)

    $cfg = Join-Path $WorkDir "$Tag.bochsrc"
    $out = Join-Path $WorkDir "$Tag.stdout"
    $log = Join-Path $WorkDir "$Tag.bochs.log"
    # 注意：romimage 不能写 address=。Bochs 3.1 里 load_BIOS 按
    # `romaddress & BIOS_MASK` 往 4MB 缓冲写，而读路径用
    # `BIOS_MAP_LAST128K` 把 0xE0000-0xFFFFF 映到 0x3E0000 起的最后 128K；
    # 一旦显式给 address=0xE0000/0xF0000，两者错位，ROM 在客户机里根本不可见。
    $lines = @(
        "romimage: file=$Bin",
        "memory: guest=16, host=32",
        "port_e9_hack: enabled=1, all_rings=1",
        "display_library: nogui",
        "log: $log",
        "ata0-master: type=none",
        "boot: disk"
    )
    Set-Content -LiteralPath $cfg -Value $lines -Encoding ascii

    $p = Start-Process -FilePath $Bochs -ArgumentList @("-q", "-f", $cfg) `
        -RedirectStandardOutput $out -RedirectStandardError (Join-Path $WorkDir "$Tag.stderr") `
        -NoNewWindow -PassThru
    if (-not $p.WaitForExit(20000)) {
        try { $p.Kill() } catch { }
        [void]$p.WaitForExit(5000)
    }    if (-not (Test-Path $out)) { return "" }
    return [System.IO.File]::ReadAllText($out)
}

function Add-Result {
    param([string]$Name, [bool]$Ok, [string]$Expected, [string]$Actual, [string]$Source, [string]$Command)
    if ($Ok) { $script:passed++ } else { $script:failed++ }
    $script:results += @{
        Name           = $Name
        Type           = "rom"
        Expected       = $Expected
        Actual         = $Actual
        Status         = if ($Ok) { "PASS" } else { "FAIL" }
        Duration       = 0
        Source         = $Source
        CompileCommand = $Command
        RunCommand     = "bochs -q -f <cfg>"
        Input          = ""
        CompileOutput  = ""
        Tokens         = ""
        Ast            = ""
        Ir             = ""
    }
}

# ============================================================
# 1) 环境用例：手写 asm -> nasm -> bochs
#    先证明"判定通道"本身可用，这条完全不经过 matum。
# ============================================================
Write-Host "  rom8086/smoke ... " -NoNewline
$srcAsm = Join-Path $PSScriptRoot "smoke_bios.asm"
$smokeBin = Join-Path $WorkDir "smoke_bios.bin"
$nasmOut = & $Nasm -f bin -o $smokeBin $srcAsm 2>&1
$smokeOk = $false
if ($LASTEXITCODE -eq 0 -and (Test-Path $smokeBin)) {
    $text = Invoke-Rom -Bin $smokeBin -Tag "smoke"
    $smokeOk = $text -match "MATUM-SMOKE"
}
if ($smokeOk) { Write-Host "PASS" -ForegroundColor Green } else { Write-Host "FAIL" -ForegroundColor Red }
Add-Result -Name "rom8086/smoke" -Ok $smokeOk -Expected "MATUM-SMOKE" `
    -Actual ($(if ($smokeOk) { "MATUM-SMOKE" } else { $nasmOut -join " " })) `
    -Source "tests/rom8086/smoke_bios.asm" -Command "nasm -f bin -o smoke_bios.bin smoke_bios.asm"

# ============================================================
# 2) 发射用例：matumc --target=8086-rom
#    断言三件事：.asm 是 16 位 NASM、.bin 是 64KB 且复位向量远跳、Bochs 输出 OK
# ============================================================
Write-Host "  rom8086/emit_loop ... " -NoNewline
$srcMtm = Join-Path $PSScriptRoot "emit_loop.mtm"
$workMtm = Join-Path $WorkDir "emit_loop.mtm"
Copy-Item -LiteralPath $srcMtm -Destination $workMtm -Force

$env:MATUM_NASM = $Nasm
$compileOut = & $Compiler "--target=8086-rom" $workMtm 2>&1
$compileExit = $LASTEXITCODE
$workAsm = Join-Path $WorkDir "emit_loop.asm"
$workBin = Join-Path $WorkDir "emit_loop.bin"

$emitOk = ($compileExit -eq 0) -and (Test-Path $workAsm) -and (Test-Path $workBin)
$detail = "exit=$compileExit"
if ($emitOk) {
    $asmText = [System.IO.File]::ReadAllText($workAsm)
    # 文件是 CRLF，`$` 在 Multiline 下停在 \n 之前，行尾的 \r 要显式吃掉
    $emitOk = ($asmText -match "(?m)^bits 16\r?$") -and ($asmText -match "(?m)^org 0\r?$")
    if (-not $emitOk) { $detail = "asm 缺 bits 16 / org 0" }
}
if ($emitOk) {
    $bytes = [System.IO.File]::ReadAllBytes($workBin)
    $emitOk = ($bytes.Length -eq 65536)
    if (-not $emitOk) { $detail = "ROM 长度 $($bytes.Length) != 65536" }
}
if ($emitOk) {
    # 复位向量在 0xFFF0：EA <off16> <seg16>，远跳到 F000:0000
    $rv = $bytes[0xFFF0]
    $emitOk = ($rv -eq 0xEA)
    if (-not $emitOk) { $detail = ("复位向量首字节 0x{0:X2} != 0xEA" -f $rv) }
}
if ($emitOk) {
    $text = Invoke-Rom -Bin $workBin -Tag "emit_loop"
    $emitOk = $text -match "OK"
    if (-not $emitOk) { $detail = "Bochs 输出里没有 OK" }
}
if ($emitOk) { Write-Host "PASS" -ForegroundColor Green } else { Write-Host "FAIL" -ForegroundColor Red }
Add-Result -Name "rom8086/emit_loop" -Ok $emitOk -Expected "OK" `
    -Actual ($(if ($emitOk) { "OK" } else { $detail })) `
    -Source "tests/rom8086/emit_loop.mtm" -Command "matumc --target=8086-rom emit_loop.mtm"

# ============================================================
# 3) 负向用例：f64 在 ROM 目标上必须编译期报错（带行号），且不产出 .bin
# ============================================================
Write-Host "  rom8086/reject_f64 ... " -NoNewline
$negMtm = Join-Path $WorkDir "reject_f64.mtm"
Copy-Item -LiteralPath (Join-Path $PSScriptRoot "reject_f64.mtm") -Destination $negMtm -Force
$negOut = (& $Compiler "--target=8086-rom" $negMtm 2>&1) -join "`n"
$negExit = $LASTEXITCODE
$negBin = Join-Path $WorkDir "reject_f64.bin"
$expect = "reject_f64.mtm:3: error: floating point is not supported on target 8086-rom"
$negOk = ($negExit -ne 0) -and ($negOut -match [regex]::Escape($expect)) -and (-not (Test-Path $negBin))
if ($negOk) { Write-Host "PASS" -ForegroundColor Green } else { Write-Host "FAIL" -ForegroundColor Red }
Add-Result -Name "rom8086/reject_f64" -Ok $negOk -Expected "(error) $expect" `
    -Actual $negOut.Trim() -Source "tests/rom8086/reject_f64.mtm" `
    -Command "matumc --target=8086-rom reject_f64.mtm"

return @{
    Passed  = $passed
    Failed  = $failed
    Total   = ($passed + $failed)
    Results = $results
    WorkDir = $WorkDir
}
