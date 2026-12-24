# tests/modules/test.ps1 — Module system tests (import, export, namespace)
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
        Name     = "modules/test_modules"
        File     = "tests/modules/test_modules.mtm"
        Type     = "run"
        ExpectOutput = "43`n8`n10`n2"
    }
    @{
        Name     = "modules/test_struct_by_value_module"
        File     = "tests/modules/test_struct_by_value_module.mtm"
        Type     = "run"
        ExpectOutput = "3`n7`n11`n3`n9"
    }
    # TC-0123 / BUG-032: 无别名 import 跨单元结构体按值返回（sret 契约）
    @{
        Name     = "modules/test_struct_return_cross_module"
        File     = "tests/modules/test_struct_return_cross_module.mtm"
        Type     = "run"
        ExpectOutput = "3`n5`n7`n13`n11`n22"
    }
    # TC-0124 / BUG-032: 跨单元导出泛型模板实例化（单态化 + 跨单元 sret）
    @{
        Name     = "modules/test_generic_cross_module"
        File     = "tests/modules/test_generic_cross_module.mtm"
        Type     = "run"
        ExpectOutput = "42`n16`n1`n24`n42"
    }
    @{
        Name     = "modules/test_private_access"
        File     = "tests/modules/test_private_access.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_private_access.mtm:5: error: symbol 'private_offset' is private"
    }
    @{
        Name     = "modules/test_circular_import"
        File     = "tests/modules/test_circular_import.mtm"
        Type     = "compile_error"
        ExpectErrors = "cycle_b.mtm:3: error: circular import"
    }
    @{
        Name     = "modules/test_export_conflict"
        File     = "tests/modules/test_export_conflict.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_export_conflict.mtm:6: error: ambiguous symbol 'shared_value'"
    }
    @{
        Name     = "modules/test_duplicate_module_name"
        File     = "tests/modules/test_duplicate_module_name.mtm"
        Type     = "compile_error"
        ExpectErrors = "duplicate_a.mtm:1: error: duplicate module name 'repeated'"
    }
    @{
        Name     = "modules/test_module_statement_order"
        File     = "tests/modules/test_module_statement_order.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_module_statement_order.mtm:3: error: module declaration must appear once"
    }
    @{
        Name     = "modules/test_invalid_module_name"
        File     = "tests/modules/test_invalid_module_name.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_invalid_module_name.mtm:2: error: invalid module name 'invalid..name'"
    }
    @{
        Name     = "modules/test_numeric_module_name"
        File     = "tests/modules/test_numeric_module_name.mtm"
        Type     = "run"
        ExpectOutput = ""
    }
    @{
        Name     = "modules/test_namespace_alias"
        File     = "tests/modules/test_namespace_alias.mtm"
        Type     = "run"
        ExpectOutput = "1`n2`n10`n20`n11`n99"
    }
    @{
        Name     = "modules/test_namespace_types"
        File     = "tests/modules/test_namespace_types.mtm"
        Type     = "run"
        ExpectOutput = "7`n30`n20`n30`n10`n40"
    }
    @{
        Name     = "modules/test_namespace_private"
        File     = "tests/modules/test_namespace_private.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_namespace_private.mtm:7: error: symbol 'a.hidden' is private"
    }
    @{
        Name     = "modules/test_namespace_alias_conflict"
        File     = "tests/modules/test_namespace_alias_conflict.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_namespace_alias_conflict.mtm:5: error: ambiguous import alias 'x'"
    }
    # TC-0022 / BUG-013：未声明标识符必须在语义阶段报错，不得把 mtm_g_xxx 发给汇编器
    @{
        Name     = "modules/undefined_ident"
        File     = "tests/modules/undefined_ident.mtm"
        Type     = "compile_error"
        ExpectErrors = "undefined_ident.mtm:8: error: undefined symbol 'nosuchname'"
    }
    @{
        Name     = "modules/undefined_ident_in_expr"
        File     = "tests/modules/undefined_ident_expr.mtm"
        Type     = "compile_error"
        ExpectErrors = "undefined_ident_expr.mtm:7: error: undefined symbol 'nosuch'"
    }
    # TC-0025: :: 静态限定链（别名调用 / 字段 / 类型 / 枚举变体）
    @{
        Name     = "modules/test_scope_alias"
        File     = "tests/modules/test_scope_alias.mtm"
        Type     = "run"
        ExpectOutput = "1`n2`n10`n20`n11`n99"
    }
    @{
        Name     = "modules/test_scope_types"
        File     = "tests/modules/test_scope_types.mtm"
        Type     = "run"
        ExpectOutput = "7`n30`n20`n30`n10`n40"
    }
    # TC-0028: 兼容退出——旧别名限定的基类/new 类型写法升为 error
    @{
        Name     = "modules/test_compat_exit_base"
        File     = "tests/modules/test_compat_exit_base.mtm"
        Type     = "compile_error"
        ExpectErrors = "error: 'a.Point' uses deprecated '.' for module alias; use 'a::Point' instead (ADR-0017)"
    }
    @{
        Name     = "modules/test_compat_exit_new_type"
        File     = "tests/modules/test_compat_exit_new_type.mtm"
        Type     = "compile_error"
        ExpectErrors = "error: 'a.Point' uses deprecated '.' for module alias; use 'a::Point' instead (ADR-0017)"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Modules"

# ------------------------------------------------------------
# TC-0028: 兼容退出后旧写法 `a.value` 必须为 error（自定义断言段）
# runner 的 compile_error 只比对诊断文本、不查退出码；这里显式同时断言
# 「非零退出 + stderr 含 error 文案」。文案沿用 TC-0025 冻结措辞，前缀升 error。
# ------------------------------------------------------------
$legacySrc = "tests/modules/test_legacy_dot_hint.mtm"
$legacyFile = Join-Path $RootDir $legacySrc
$legacyExe = Join-Path $result.WorkDir "legacy_dot_hint.exe"
# TC-0028 兼容退出：旧别名限定 . 写法升为 error，退出码非 0
$legacyErr = & $Compiler -o $legacyExe $legacyFile 2>&1 | Out-String
$legacyExit = $LASTEXITCODE
# 冻结文案（TC-0027/0028 逐字引用）：前缀升 error，后半句沿用
$wantError = "error: 'a.value' uses deprecated '.' for module alias; use 'a::value' instead (ADR-0017)"
$legacyPassed = ($legacyExit -ne 0) -and ($legacyErr -match [regex]::Escape($wantError))
if ($legacyPassed) {
    Write-Host "  modules/legacy_dot_hint ... PASS" -ForegroundColor Green
} else {
    Write-Host "  modules/legacy_dot_hint ... FAIL (exit=$legacyExit, err=$($legacyErr -match [regex]::Escape($wantError)))" -ForegroundColor Red
}
$result.Passed += [int]$legacyPassed
$result.Failed += [int](-not $legacyPassed)
$result.Total += 1
$legacyResults = @(@{
    Name = "modules/legacy_dot_hint"; Type = "compile_error"
    Expected = "exit != 0; stderr contains: $wantError"
    Actual = "exit=$legacyExit; stderr='$($legacyErr -replace "`n",' | ')'"
    Status = if ($legacyPassed) { "PASS" } else { "FAIL" }
    Duration = 0
    Source = [IO.File]::ReadAllText($legacyFile, [Text.Encoding]::UTF8)
    CompileCommand = "$Compiler -o legacy_dot_hint.exe $legacySrc"
    RunCommand = ""; Input = ""; CompileOutput = $legacyErr; Tokens = ""; Ast = ""; Ir = ""
})
$result.Results = @($result.Results) + $legacyResults

# ------------------------------------------------------------
# TC-0132 切片 1：13 个 src/lib/*.mtm 均须有按 core/alloc/std 分层归类的
# module 声明（无匿名模块）；C11 前端按文件独立加载预置单元，
# 因此这些声明不再触发「每缓冲仅容一条 module 声明」约束。
# ------------------------------------------------------------
$expectedStdlibModules = @{
    "core.mtm"               = "core"
    "memory.mtm"             = "core.memory"
    "ByteBuffer.mtm"         = "core.bytebuffer"
    "alloc.mtm"              = "alloc"
    "alloc_heap.mtm"         = "alloc.heap"
    "buffer.mtm"             = "alloc.buffer"
    "jsonc.mtm"              = "alloc.jsonc"
    "sys.mtm"                = "std.sys"
    "stdio_intrinsics.mtm"   = "std.stdio_intrinsics"
    "stdio.mtm"              = "std.stdio"
    "stdio_linux.mtm"        = "std.stdio_linux"
    "stdio_win.mtm"          = "std.stdio_win"
    "fileio_intrinsics.mtm"  = "std.fileio_intrinsics"
    "fileio.mtm"             = "std.fileio"
}
$declFailures = @()
$declCount = 0
$declTexts = @()
foreach ($entry in $expectedStdlibModules.GetEnumerator() | Sort-Object Name) {
    $declCount += 1
    $libFile = Join-Path $RootDir "src\lib\$($entry.Key)"
    $libText = if (Test-Path $libFile) { [IO.File]::ReadAllText($libFile, [Text.Encoding]::UTF8) } else { "" }
    $declTexts += "$($entry.Key)=$($entry.Value)"
    $m = [regex]::Match($libText, "(?m)^\s*module\s+([A-Za-z0-9_.]+)\s*;")
    if (-not $m.Success -or $m.Groups[1].Value -ne $entry.Value) {
        $found = if ($m.Success) { $m.Groups[1].Value } else { "<none>" }
        $declFailures += "$($entry.Key): expected '$($entry.Value)', got '$found'"
    }
}
$declPassed = ($declFailures.Count -eq 0)
if ($declPassed) {
    Write-Host "  modules/stdlib_module_declarations ... PASS" -ForegroundColor Green
} else {
    Write-Host "  modules/stdlib_module_declarations ... FAIL ($($declFailures -join '; '))" -ForegroundColor Red
}
$result.Passed += [int]$declPassed
$result.Failed += [int](-not $declPassed)
$result.Total += 1
$declResults = @(@{
    Name = "modules/stdlib_module_declarations"; Type = "compile_error"
    Expected = "all $declCount src/lib/*.mtm files declare the expected core/alloc/std module name"
    Actual = if ($declPassed) { "all $declCount matched" } else { $declFailures -join '; ' }
    Status = if ($declPassed) { "PASS" } else { "FAIL" }
    Duration = 0
    Source = ($declTexts -join "`n")
    CompileCommand = ""; RunCommand = ""; Input = ""
    CompileOutput = ""; Tokens = ""; Ast = ""; Ir = ""
})
$result.Results = @($result.Results) + $declResults

# ------------------------------------------------------------
# TC-0133：core.memory 不得包含 L1 堆原语；L1 归属 alloc.heap
# （FR-33「core 层保持无堆」/ ADR-0030 决策 1）
# ------------------------------------------------------------
$coreMemFile = Join-Path $RootDir "src\lib\memory.mtm"
$allocHeapFile = Join-Path $RootDir "src\lib\alloc_heap.mtm"
$coreMemText = if (Test-Path $coreMemFile) { [IO.File]::ReadAllText($coreMemFile, [Text.Encoding]::UTF8) } else { "" }
$allocHeapText = if (Test-Path $allocHeapFile) { [IO.File]::ReadAllText($allocHeapFile, [Text.Encoding]::UTF8) } else { "" }
$heapDeclRe = '(?m)^\s*extern\s+function\s+(malloc|realloc|free)\s*\('
$heapFnRe = '(?m)^\s*export\s+(unsafe\s+)?function\s+(alloc|dealloc)\s*\('
$heapReasons = @()
if ([regex]::IsMatch($coreMemText, $heapDeclRe) -or [regex]::IsMatch($coreMemText, $heapFnRe)) {
    $heapReasons += "core.memory still declares L1 heap primitives"
}
if (-not [regex]::IsMatch($allocHeapText, '(?m)^\s*module\s+alloc\.heap\s*;')) {
    $heapReasons += "alloc_heap.mtm missing 'module alloc.heap;'"
}
foreach ($sym in @("malloc", "realloc", "free")) {
    if (-not [regex]::IsMatch($allocHeapText, "(?m)^\s*extern\s+function\s+$sym\s*\(")) {
        $heapReasons += "alloc.heap missing extern $sym"
    }
}
foreach ($sym in @("alloc", "dealloc")) {
    if (-not [regex]::IsMatch($allocHeapText, "(?m)^\s*export\s+(unsafe\s+)?function\s+$sym\s*\(")) {
        $heapReasons += "alloc.heap missing export function $sym"
    }
}
$heapPassed = ($heapReasons.Count -eq 0)
if ($heapPassed) {
    Write-Host "  modules/core_memory_no_heap ... PASS" -ForegroundColor Green
} else {
    Write-Host "  modules/core_memory_no_heap ... FAIL ($($heapReasons -join '; '))" -ForegroundColor Red
}
$result.Passed += [int]$heapPassed
$result.Failed += [int](-not $heapPassed)
$result.Total += 1
$heapResults = @(@{
    Name = "modules/core_memory_no_heap"; Type = "compile_error"
    Expected = "core.memory contains no malloc/realloc/free/alloc/dealloc; alloc.heap owns all L1 heap primitives"
    Actual = if ($heapPassed) { "L1 heap primitives isolated in alloc.heap" } else { $heapReasons -join '; ' }
    Status = if ($heapPassed) { "PASS" } else { "FAIL" }
    Duration = 0
    Source = ($coreMemText + "`n" + $allocHeapText)
    CompileCommand = ""; RunCommand = ""; Input = ""
    CompileOutput = ""; Tokens = ""; Ast = ""; Ir = ""
})
$result.Results = @($result.Results) + $heapResults
return $result
