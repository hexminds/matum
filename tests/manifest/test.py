"""tests/manifest/test.py — matum.toml restricted manifest parsing (TC-0029 / T-16 ①a)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {"Name": "manifest/unknown_field", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/manifest/unknown_field.toml"], "ExpectErrors": "unknown_field.toml:5: error: unknown field 'bogus'"},
    {"Name": "manifest/bad_value", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/manifest/bad_value.toml"], "ExpectErrors": "bad_value.toml:4: error: field 'version' must be a string"},
    {"Name": "manifest/missing_field", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/manifest/missing_field.toml"], "ExpectErrors": "missing_field.toml: error: missing required field 'version'"},
    {"Name": "manifest/dup_field", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/manifest/dup_field.toml"], "ExpectErrors": "dup_field.toml:3: error: duplicate field 'name'"},
    {"Name": "manifest/bad_semver", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/manifest/bad_semver.toml"], "ExpectErrors": "bad_semver.toml:4: error: invalid semantic version '1.2'"},
    {"Name": "manifest/bad_ident", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/manifest/bad_ident.toml"], "ExpectErrors": "bad_ident.toml:2: error: invalid package name '9bad'"},
    {"Name": "manifest/with_source", "File": "tests/manifest/with_source.mtm", "Type": "run", "CompilerArgs": ["--manifest", "tests/manifest/good.toml"], "ExpectOutput": "42"},
    {"Name": "manifest/missing_file", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/manifest/no_such.toml"], "ExpectErrors": "no_such.toml: error: cannot read manifest file"},
    {"Name": "manifest/dup_deps", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/manifest/dup_deps.toml"], "ExpectErrors": "dup_deps.toml:6: error: duplicate field 'dependencies'"},
    {"Name": "manifest/bad_id", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/manifest/bad_id.toml"], "ExpectErrors": "bad_id.toml:3: error: invalid package id 'nodot'"},
    {"Name": "manifest/array_value", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/manifest/array_value.toml"], "ExpectErrors": "array_value.toml:2: error: field 'name' must be a string"},
    {"Name": "manifest/sl04_leading_zero", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "SkipCompiler": "self-hosted", "CompilerArgs": ["--manifest", "tests/manifest/sl04_leading_zero.toml"], "ExpectErrors": "sl04_leading_zero.toml:4: error: invalid semantic version '01.2.3'"},
    {"Name": "manifest/sl04_overflow", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "SkipCompiler": "self-hosted", "CompilerArgs": ["--manifest", "tests/manifest/sl04_overflow.toml"], "ExpectErrors": "sl04_overflow.toml:4: error: invalid semantic version '999999999999.0.0'"},
]

CLI_CASES = [
    {"Name": "manifest/good", "Args": ["--manifest", "tests/manifest/good.toml"], "ExpectOutput": "name=hello\nid=demo.hello\nversion=1.2.3\ndeps=0"},
    {"Name": "manifest/with_deps", "Args": ["--manifest", "tests/manifest/with_deps.toml"], "ExpectOutput": "name=app\nid=demo.app\nversion=0.1.0\ndeps=2"},
    {"Name": "manifest/comments", "Args": ["--manifest", "tests/manifest/comments.toml"], "ExpectOutput": "name=spaced\nid=t.spaced\nversion=2.0.0\ndeps=0"},
    {"Name": "manifest/empty_deps", "Args": ["--manifest", "tests/manifest/empty_deps.toml"], "ExpectOutput": "name=nodeps\nid=d.nodeps\nversion=0.1.0\ndeps=0"},
]

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category="Manifest")
    tr.run_cli_cases(res, CLI_CASES, comp, ROOT)
    tr.emit_suite_result(res)
