"""tests/basics/test.py — Basic language feature tests."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {"Name": "basics/HelloWorld", "File": "tests/basics/HelloWorld.mtm", "Type": "run", "ExpectOutput": "Hello, World!"},
    {"Name": "basics/test_arithmetic", "File": "tests/basics/test_arithmetic.mtm", "Type": "run", "ExpectOutput": "3\n7\n20\n3\n2\n14\n40"},
    {"Name": "basics/test_literals", "File": "tests/basics/test_literals.mtm", "Type": "run", "ExpectOutput": "255\n10\n17\n255\n4294967295\n42\n3\n9223372036854775807\n65536\n1"},
    {"Name": "basics/test_octal_separators", "File": "tests/basics/test_octal_separators.mtm", "Type": "run", "ExpectOutput": "15\n511\n1000000\n65535\n170\n63\n46\n9223372036854775807\n1000.1\n1.0001\n7"},
    {"Name": "basics/test_literal_contexts", "File": "tests/basics/test_literal_contexts.mtm", "Type": "run", "ExpectOutput": "10\n15\n65535\n16\n64\n255\n1000\n255\n4294967296\n15"},
    {"Name": "basics/test_invalid_separator", "File": "tests/basics/test_invalid_separator.mtm", "Type": "compile_error", "ExpectErrors": "test_invalid_separator.mtm:3:18: error: invalid integer literal '1__0'"},
    {"Name": "basics/test_invalid_octal", "File": "tests/basics/test_invalid_octal.mtm", "Type": "compile_error", "ExpectErrors": "test_invalid_octal.mtm:3:11: error: invalid octal literal '0o8'"},
    {"Name": "basics/test_negative_prefixed_literal", "File": "tests/basics/test_negative_prefixed_literal.mtm", "Type": "compile_error", "ExpectErrors": "test_negative_prefixed_literal.mtm:3: error: '-' cannot prefix a hexadecimal, octal or binary literal '0xFF'"},
    {"Name": "basics/test_invalid_literal", "File": "tests/basics/test_invalid_literal.mtm", "Type": "compile_error", "ExpectErrors": "test_invalid_literal.mtm:3:11: error: invalid binary literal '0b102'"},
    {"Name": "basics/test_let_missing_type", "File": "tests/basics/test_let_missing_type.mtm", "Type": "compile_error", "ExpectErrors": "expected :"},
    {"Name": "basics/test_bitwise", "File": "tests/basics/test_bitwise.mtm", "Type": "run", "ExpectOutput": "=== Bitwise AND ===0\n170\n=== Bitwise OR ===255\n60\n=== Bitwise XOR ===240\n255\n=== Bitwise NOT ===-1\n-16\n=== Left Shift ===1\n2\n4\n16\n12\n=== Right Shift ===16\n8\n4\n1\n=== Combined ===15\n19"},
]

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category="Basics")

    # TC-0024: :: 词法快照断言
    scope_src = "tests/basics/test_scope_token.mtm"
    scope_dump = tr.get_compiler_dump_text(comp, [], ROOT / scope_src, Path(res["WorkDir"]))
    scope_tokens = scope_dump["Tokens"]
    tok_lines = scope_tokens.splitlines()
    scope_lines = [l for l in tok_lines if re.search(r"SCOPE\s+'::'", l)]
    colon_at_type = [l for l in tok_lines if re.search(r":\s+':'\s*$", l) and "line 4:" in l]
    triple_split = [l for l in tok_lines if "line 6:" in l and re.search(r"SCOPE\s+'::'", l)]
    scope_ok = len(scope_lines) == 2 and len(colon_at_type) == 1 and len(triple_split) == 1
    tr.add_custom_result(
        res,
        "basics/scope_token_lex",
        "token_dump",
        "SCOPE '::' x1 at line 5; ':' kept at type annotation",
        "SCOPE x1, colon kept" if scope_ok else f"SCOPE x{len(scope_lines)}; dump: {scope_tokens.replace(chr(10), ' | ')}",
        scope_ok,
        command=f"{comp} --tokens -S -c <dump.asm> {scope_src}",
        source=(ROOT / scope_src).read_text(encoding="utf-8", errors="replace"),
        tokens=scope_tokens,
    )
    tr.emit_suite_result(res)
