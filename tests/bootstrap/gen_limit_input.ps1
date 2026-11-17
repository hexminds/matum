# tests/bootstrap/gen_limit_input.ps1 - 生成"刚好超过自举前端容量"的输入（TC-0016）
#
# 自举前端（matumc.mtm → bootstrap/stage1.exe）的符号表是定长数组，超限时旧实现
# 会静默写穿到相邻表。这里按类别生成刚过限的输入，交给 stage1 断言"必须报错"。
#
# 用法：.\gen_limit_input.ps1 -Kind tokens|locals|globals -OutFile <路径>
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet("tokens", "locals", "globals")]
    [string]$Kind,

    [Parameter(Mandatory = $true)]
    [string]$OutFile
)

# 各类的上限（与 matumc.mtm 里 cap_* 一致）
$Caps = @{ tokens = 65536; locals = 512; globals = 256 }

$lines = New-Object System.Collections.Generic.List[string]

switch ($Kind) {
    "tokens" {
        # 合法程序在前、超量 `;` 在后：旧实现里 tok_types[65536+] 会覆盖
        # tok_str_start[0..]，早期 token 的字符串偏移被类型值顶掉，产物里函数消失。
        $lines.Add("function answer(): int { return 42; }")
        $lines.Add("function main(): int { return answer(); }")
        # 每个 `;` 是一个 token，总量要越过 65536
        $lines.Add((";" * ($Caps.tokens + 500)))
    }
    "locals" {
        $lines.Add("function main(): int {")
        for ($i = 0; $i -le $Caps.locals; $i++) {
            $lines.Add("    let v$i`: i32 = 1;")
        }
        $lines.Add("    return 0;")
        $lines.Add("}")
    }
    "globals" {
        for ($i = 0; $i -le $Caps.globals; $i++) {
            $lines.Add("let g$i`: i32 = $i;")
        }
        $lines.Add("function main(): int {")
        $lines.Add("    return 0;")
        $lines.Add("}")
    }
}

$text = ($lines -join "`n") + "`n"
$dir = Split-Path -Parent $OutFile
if ($dir -and -not (Test-Path $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
# 无 BOM：stage1 逐字节读输入，BOM 会变成非法 token
[System.IO.File]::WriteAllText($OutFile, $text, (New-Object System.Text.UTF8Encoding($false)))
