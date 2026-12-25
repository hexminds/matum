# tests/depspec/test.ps1 — dependency spec syntax (TC-0031 / T-16 ①c)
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

# 范围表达式（^ / ~ / >= / ||）解析属 C11 编译驱动层（TC-0136/0137，ADR-0042 C6 规定
# 自举前端不参与、任务卡禁止改动 compiler/src/*.mtm）。自举前端 l2_stage3 仍只接受
# 精确 semver 或 '*'，故所有范围相关用例带 SkipCompiler="l2_stage3"，在 L2 复验下跳过。

# --- 错误路径：共享 runner 的 compile_error 断言（stderr 诊断匹配，字面量子串）
# 素材行号固定：dependencies 在第 6 行（见 tests/depspec/*.toml 的统一头部）。
$TestCases = @(
    @{
        Name     = "depspec/unknown_scheme"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/unknown_scheme.toml", "--check-specs")
        ExpectErrors = "unknown_scheme.toml:6: error: invalid dependency spec 'svn:trunk' for alias 'a': unknown scheme 'svn' (expected 'path:', 'registry:' or 'git:')"
    }
    @{
        Name     = "depspec/no_scheme"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/no_scheme.toml", "--check-specs")
        ExpectErrors = "no_scheme.toml:6: error: invalid dependency spec '../math' for alias 'a': missing scheme (expected 'path:', 'registry:' or 'git:')"
    }
    @{
        Name     = "depspec/upper_scheme"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/upper_scheme.toml", "--check-specs")
        ExpectErrors = "upper_scheme.toml:6: error: invalid dependency spec 'Path:../math' for alias 'a': unknown scheme 'Path' (expected 'path:', 'registry:' or 'git:')"
    }
    @{
        Name     = "depspec/abs_path"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/abs_path.toml", "--check-specs")
        ExpectErrors = "abs_path.toml:6: error: invalid dependency spec 'path:/usr/lib' for alias 'a': path must be relative, not absolute"
    }
    @{
        Name     = "depspec/backslash"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/backslash.toml", "--check-specs")
        ExpectErrors = "backslash.toml:6: error: invalid dependency spec 'path:C:\src\math' for alias 'a': path must not contain a backslash"
    }
    @{
        Name     = "depspec/path_hash"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/path_hash.toml", "--check-specs")
        ExpectErrors = "path_hash.toml:6: error: invalid dependency spec 'path:../a#b' for alias 'a': path must not contain '#'"
    }
    @{
        Name     = "depspec/path_empty"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/path_empty.toml", "--check-specs")
        ExpectErrors = "path_empty.toml:6: error: invalid dependency spec 'path:' for alias 'a': path must not be empty"
    }
    @{
        Name     = "depspec/registry_single"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/registry_single.toml", "--check-specs")
        ExpectErrors = "registry_single.toml:6: error: invalid dependency spec 'registry:v1' for alias 'a': registry id must be of the form owner.name"
    }
    @{
        # ADR-0042 D1：build 元数据不在锁格式与范围语法内，明确拒绝
        Name     = "depspec/registry_range_build"
        SkipCompiler = "l2_stage3"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/registry_range_build.toml", "--check-specs")
        ExpectErrors = "registry_range_build.toml:6: error: invalid dependency spec 'registry:acme.json@1.2.3+build' for alias 'a': registry version range is invalid: build metadata ('+') is not supported"
    }
    @{
        # ADR-0042 D1：部分版本（缺段）一律拒绝，不做补零解释
        Name     = "depspec/registry_range_partial"
        SkipCompiler = "l2_stage3"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/registry_range_partial.toml", "--check-specs")
        ExpectErrors = "registry_range_partial.toml:6: error: invalid dependency spec 'registry:acme.json@>=1.2' for alias 'a': registry version range is invalid: expected three-part version MAJOR.MINOR.PATCH"
    }
    @{
        Name     = "depspec/registry_range_bad_op"
        SkipCompiler = "l2_stage3"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/registry_range_bad_op.toml", "--check-specs")
        ExpectErrors = "registry_range_bad_op.toml:6: error: invalid dependency spec 'registry:acme.json@^^1.2.3' for alias 'a': registry version range is invalid: expected a version like 1.2.3"
    }
    @{
        Name     = "depspec/registry_range_dangling"
        SkipCompiler = "l2_stage3"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/registry_range_dangling.toml", "--check-specs")
        ExpectErrors = "registry_range_dangling.toml:6: error: invalid dependency spec 'registry:acme.json@>=1.2.3<' for alias 'a': registry version range is invalid: expected a version like 1.2.3"
    }
    @{
        Name     = "depspec/registry_two_part"
        SkipCompiler = "l2_stage3"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/registry_two_part.toml", "--check-specs")
        ExpectErrors = "registry_two_part.toml:6: error: invalid dependency spec 'registry:acme.json@1.2' for alias 'a': registry version range is invalid: expected three-part version MAJOR.MINOR.PATCH"
    }
    @{
        Name     = "depspec/registry_at_twice"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/registry_at_twice.toml", "--check-specs")
        ExpectErrors = "registry_at_twice.toml:6: error: invalid dependency spec 'registry:acme.json@1.2.3@x' for alias 'a': registry spec must not contain more than one '@'"
    }
    @{
        Name     = "depspec/git_ssh"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/git_ssh.toml", "--check-specs")
        ExpectErrors = "git_ssh.toml:6: error: invalid dependency spec 'git:ssh://example.com/a.git' for alias 'a': git url must start with https://"
    }
    @{
        Name     = "depspec/git_userinfo"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/git_userinfo.toml", "--check-specs")
        ExpectErrors = "git_userinfo.toml:6: error: invalid dependency spec 'git:https://u:p@example.com/a.git' for alias 'a': git url must not contain userinfo"
    }
    @{
        Name     = "depspec/git_short_rev"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/git_short_rev.toml", "--check-specs")
        ExpectErrors = "git_short_rev.toml:6: error: invalid dependency spec 'git:https://example.com/a.git#abc' for alias 'a': git revision must be 7 to 40 hex digits"
    }
    @{
        Name     = "depspec/git_non_hex"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/git_non_hex.toml", "--check-specs")
        ExpectErrors = "git_non_hex.toml:6: error: invalid dependency spec 'git:https://example.com/a.git#zzzzzzz' for alias 'a': git revision must be 7 to 40 hex digits"
    }
    @{
        Name     = "depspec/space"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/space.toml", "--check-specs")
        ExpectErrors = "space.toml:6: error: invalid dependency spec 'path:../a b' for alias 'a': spec must be ASCII without spaces or tabs"
    }
    @{
        Name     = "depspec/empty_spec"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/empty_spec.toml", "--check-specs")
        ExpectErrors = "empty_spec.toml:6: error: invalid dependency spec '' for alias 'a': empty spec (expected 'path:', 'registry:' or 'git:')"
    }
    @{
        # 两阶段边界（ADR-0019 D4）：同一个非法 spec 在 --manifest 单独使用时仍成功，
        # 只有加上 --check-specs 才报错。
        Name     = "depspec/two_phase_boundary"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/manifest/with_deps.toml", "--check-specs")
        ExpectErrors = "with_deps.toml:6: error: invalid dependency spec 'registry:v1' for alias 'json': registry id must be of the form owner.name"
    }
    # --- SL-02 / TC-0142：前导零、溢出与 ^/~ 上界回绕（SemVer 2.0.0） ---
    @{
        Name     = "depspec/sl02_leading_zero"
        SkipCompiler = "l2_stage3"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/sl02_leading_zero.toml", "--check-specs")
        ExpectErrors = "sl02_leading_zero.toml:6: error: invalid dependency spec 'registry:acme.json@01.2.3' for alias 'a': registry version range is invalid: version numbers must not have leading zeros"
    }
    @{
        Name     = "depspec/sl02_leading_zero_range"
        SkipCompiler = "l2_stage3"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/sl02_leading_zero_range.toml", "--check-specs")
        ExpectErrors = "sl02_leading_zero_range.toml:6: error: invalid dependency spec 'registry:acme.json@^01.2.3' for alias 'a': registry version range is invalid: version numbers must not have leading zeros"
    }
    @{
        Name     = "depspec/sl02_overflow"
        SkipCompiler = "l2_stage3"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/sl02_overflow.toml", "--check-specs")
        ExpectErrors = "sl02_overflow.toml:6: error: invalid dependency spec 'registry:acme.json@999999999999.0.0' for alias 'a': registry version range is invalid: version number is out of range"
    }
    @{
        Name     = "depspec/sl02_caret_overflow"
        SkipCompiler = "l2_stage3"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/sl02_caret_overflow.toml", "--check-specs")
        ExpectErrors = "sl02_caret_overflow.toml:6: error: invalid dependency spec 'registry:acme.json@^4294967295.0.0' for alias 'a': registry version range is invalid: version range upper bound overflow"
    }
    @{
        Name     = "depspec/sl02_tilde_overflow"
        SkipCompiler = "l2_stage3"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/sl02_tilde_overflow.toml", "--check-specs")
        ExpectErrors = "sl02_tilde_overflow.toml:6: error: invalid dependency spec 'registry:acme.json@~0.4294967295.0' for alias 'a': registry version range is invalid: version range upper bound overflow"
    }
    # --- SL-12 / TC-0144：ADR-0042 D1 不支持运算符边界 ---
    @{
        Name     = "depspec/sl12_reject_neq"
        SkipCompiler = "l2_stage3"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/sl12_reject_neq.toml", "--check-specs")
        ExpectErrors = "sl12_reject_neq.toml:6: error: invalid dependency spec 'registry:acme.json@!=1.2.3' for alias 'a': registry version range is invalid: expected a version like 1.2.3"
    }
    @{
        Name     = "depspec/sl12_reject_comma"
        SkipCompiler = "l2_stage3"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/sl12_reject_comma.toml", "--check-specs")
        ExpectErrors = "sl12_reject_comma.toml:6: error: invalid dependency spec 'registry:acme.json@>=1.0.0,<2.0.0' for alias 'a': registry version range is invalid: expected a version like 1.2.3"
    }
    @{
        Name     = "depspec/sl12_reject_range_space"
        SkipCompiler = "l2_stage3"
        File     = "tests/manifest/empty.mtm"
        Type     = "compile_error"
        CompilerArgs = @("--manifest", "tests/depspec/sl12_reject_range_space.toml", "--check-specs")
        ExpectErrors = "spec must be ASCII without spaces or tabs"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Dependency Spec"

# --- 正常路径 + CLI 契约：被测对象是编译器自身的 stdout / stderr，故在本套件内断言
# （与 tests/manifest、tests/lockfile 同法；runner 的 run 型断言的是产物程序输出）。
$cliCases = @(
    @{
        Name         = "depspec/path_rel"
        Args         = @("--manifest", "tests/depspec/path_rel.toml", "--check-specs")
        ExpectOutput = "spec=a scheme=path target=../math version=- rev=-"
    }
    @{
        Name         = "depspec/registry_pin"
        Args         = @("--manifest", "tests/depspec/registry_pin.toml", "--check-specs")
        ExpectOutput = "spec=a scheme=registry target=acme.json version=1.2.3 rev=-"
    }
    @{
        # 省略 @version 归一化为 "*"（ADR-0019 D1 显式规则）
        Name         = "depspec/registry_star"
        Args         = @("--manifest", "tests/depspec/registry_star.toml", "--check-specs")
        ExpectOutput = "spec=a scheme=registry target=acme.json version=* rev=-"
    }
    @{
        # ADR-0042 D1：范围表达式被接受，并打印归一化展开（^1.2.3 ≡ >=1.2.3, <2.0.0）
        Name         = "depspec/registry_range"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/depspec/registry_range.toml", "--check-specs")
        ExpectOutput = "spec=a scheme=registry target=acme.json version=^1.2.3 rev=-`nrange=a req=^1.2.3 expanded=>=1.2.3,<2.0.0"
    }
    @{
        # ^0.2.3 的上界是 0.3.0（不是 1.0.0）
        Name         = "depspec/registry_range_caret_zero"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/depspec/registry_range_caret_zero.toml", "--check-specs")
        ExpectOutput = "spec=a scheme=registry target=acme.json version=^0.2.3 rev=-`nrange=a req=^0.2.3 expanded=>=0.2.3,<0.3.0"
    }
    @{
        # ^0.0.3 退化为精确版本
        Name         = "depspec/registry_range_caret_zz"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/depspec/registry_range_caret_zz.toml", "--check-specs")
        ExpectOutput = "spec=a scheme=registry target=acme.json version=^0.0.3 rev=-`nrange=a req=^0.0.3 expanded==0.0.3"
    }
    @{
        # ~1.2.3 ≡ >=1.2.3, <1.3.0
        Name         = "depspec/registry_range_tilde"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/depspec/registry_range_tilde.toml", "--check-specs")
        ExpectOutput = "spec=a scheme=registry target=acme.json version=~1.2.3 rev=-`nrange=a req=~1.2.3 expanded=>=1.2.3,<1.3.0"
    }
    @{
        # || 是并集
        Name         = "depspec/registry_range_union"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/depspec/registry_range_union.toml", "--check-specs")
        ExpectOutput = "spec=a scheme=registry target=acme.json version=^1.0.0||^2.0.0 rev=-`nrange=a req=^1.0.0||^2.0.0 expanded=>=1.0.0,<2.0.0||>=2.0.0,<3.0.0"
    }
    @{
        # 显式交集：>=1.2.3 与 <2.0.0 直接拼接（无空格、无逗号）
        Name         = "depspec/registry_range_explicit"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/depspec/registry_range_explicit.toml", "--check-specs")
        ExpectOutput = "spec=a scheme=registry target=acme.json version=>=1.2.3<2.0.0 rev=-`nrange=a req=>=1.2.3<2.0.0 expanded=>=1.2.3,<2.0.0"
    }
    @{
        # 短 rev 原样保留，不补齐成 40 位（补齐只发生在写锁文件时）
        Name         = "depspec/git_short"
        Args         = @("--manifest", "tests/depspec/git_short.toml", "--check-specs")
        ExpectOutput = "spec=a scheme=git target=https://example.com/a.git version=- rev=3f2a1b9"
    }
    @{
        Name         = "depspec/multi"
        Args         = @("--manifest", "tests/depspec/multi.toml", "--check-specs")
        ExpectOutput = "spec=m scheme=path target=../math version=- rev=-`nspec=j scheme=registry target=acme.json version=1.2.3 rev=-`nspec=g scheme=git target=https://example.com/a.git version=- rev=3f2a1b9"
    }
    @{
        Name          = "depspec/requires_manifest"
        Args          = @("--check-specs")
        ExpectError   = "error: --check-specs requires --manifest <file>"
    }
    # --- SL-12 / TC-0144：边界展开矩阵 ---
    @{
        Name         = "depspec/sl12_tilde_zero_zero"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/depspec/sl12_tilde_zero_zero.toml", "--check-specs")
        ExpectOutput = "spec=a scheme=registry target=acme.json version=~0.0.3 rev=-`nrange=a req=~0.0.3 expanded=>=0.0.3,<0.1.0"
    }
    @{
        Name         = "depspec/sl12_explicit_eq"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/depspec/sl12_explicit_eq.toml", "--check-specs")
        ExpectOutput = "spec=a scheme=registry target=acme.json version==1.2.3 rev=-`nrange=a req==1.2.3 expanded==1.2.3"
    }
    @{
        Name         = "depspec/sl12_multi_union"
        SkipCompiler = "l2_stage3"
        Args         = @("--manifest", "tests/depspec/sl12_multi_union.toml", "--check-specs")
        ExpectOutput = "spec=a scheme=registry target=acme.json version=>=1.0.0<1.5.0||>=2.0.0<3.0.0 rev=-`nrange=a req=>=1.0.0<1.5.0||>=2.0.0<3.0.0 expanded=>=1.0.0,<1.5.0||>=2.0.0,<3.0.0"
    }
)

$cliResults = @()
foreach ($c in $cliCases) {
    if ($c.ContainsKey("SkipCompiler") -and $c.SkipCompiler -and $Compiler -match $c.SkipCompiler) {
        Write-Host "  $($c.Name) ... [SKIP] (compiler skipped: $($c.SkipCompiler))" -ForegroundColor DarkGray
        continue
    }
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $raw = & $Compiler @($c.Args) 2>&1
    $exit = $LASTEXITCODE
    $sw.Stop()

    $actual = (($raw | Out-String) -replace "`r`n", "`n").Trim()
    if ($c.ContainsKey("ExpectError")) {
        $expect = $c.ExpectError
        $pass = ($exit -ne 0 -and $actual.Contains($expect))
    } else {
        $expect = ($c.ExpectOutput -replace '`n', "`n").Trim()
        $pass = ($exit -eq 0 -and $actual -eq $expect)
    }
    if ($pass) { $result.Passed++ } else { $result.Failed++ }
    $result.Total++

    $cliResults += @{
        Name           = $c.Name
        Type           = "cli"
        Expected       = $expect -replace "`n", '\n'
        Actual         = $actual
        Status         = if ($pass) { "PASS" } else { "FAIL" }
        Duration       = $sw.ElapsedMilliseconds
        Source         = ""
        CompileCommand = "$Compiler $($c.Args -join ' ')"
        RunCommand     = ""
        Input          = ""
        CompileOutput  = if ($pass) { "" } else { $actual }
        Tokens         = ""
        Ast            = ""
        Ir             = ""
    }
    $mark = if ($pass) { "PASS" } else { "FAIL" }
    $color = if ($pass) { "Green" } else { "Red" }
    Write-Host "  $($c.Name) ... $mark" -ForegroundColor $color
    if (-not $pass) {
        Write-Host "    expected: $expect" -ForegroundColor DarkGray
        Write-Host "    actual  : $actual (exit=$exit)" -ForegroundColor DarkGray
    }
}

$result.Results = @($result.Results) + $cliResults
return $result
