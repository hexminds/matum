"""tests/lockfile/test.py — matum.lock v1 parsing (TC-0030 / T-16 ①b)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {"Name": "lockfile/missing_version", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--lock", "tests/lockfile/missing_version.lock"], "ExpectErrors": "missing_version.lock:1: error: lock file must start with 'version = 1'"},
    {"Name": "lockfile/bad_version", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--lock", "tests/lockfile/bad_version.lock"], "ExpectErrors": "bad_version.lock:1: error: unsupported lock format version '2' (expected 1)"},
    {"Name": "lockfile/field_order", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--lock", "tests/lockfile/field_order.lock"], "ExpectErrors": "field_order.lock:6: error: field 'checksum' out of order (expected 'source')"},
    {"Name": "lockfile/unknown_field", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--lock", "tests/lockfile/unknown_field.lock"], "ExpectErrors": "unknown_field.lock:6: error: unknown field 'license' in [[package]]"},
    {"Name": "lockfile/missing_field", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--lock", "tests/lockfile/missing_field.lock"], "ExpectErrors": "missing_field.lock:3: error: field 'source' is missing in [[package]]"},
    {"Name": "lockfile/dup_package", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--lock", "tests/lockfile/dup_package.lock"], "ExpectErrors": "dup_package.lock: error: duplicate package 'acme.json' version '1.2.3'"},
    {"Name": "lockfile/unsorted", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--lock", "tests/lockfile/unsorted.lock"], "ExpectErrors": "unsorted.lock: error: packages must be sorted by (name, version)"},
    {"Name": "lockfile/bad_checksum", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--lock", "tests/lockfile/bad_checksum.lock"], "ExpectErrors": "bad_checksum.lock: error: invalid checksum 'sha256:ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789'"},
    {"Name": "lockfile/bad_source_registry", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--lock", "tests/lockfile/bad_source_registry.lock"], "ExpectErrors": "bad_source_registry.lock: error: invalid source 'registry:acme.json@1.2.3'"},
    {"Name": "lockfile/bad_source_git", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--lock", "tests/lockfile/bad_source_git.lock"], "ExpectErrors": "bad_source_git.lock: error: invalid source 'git:https://example.com/util.git#abc1234'"},
    {"Name": "lockfile/comment", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--lock", "tests/lockfile/comment.lock"], "ExpectErrors": "comment.lock:2: error: comments are not allowed in lock file"},
    {"Name": "lockfile/no_blank", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--lock", "tests/lockfile/no_blank.lock"], "ExpectErrors": "no_blank.lock:2: error: expected exactly one blank line before [[package]]"},
    {"Name": "lockfile/missing_file", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--lock", "tests/lockfile/no_such.lock"], "ExpectErrors": "no_such.lock: error: cannot read lock file"},
    {"Name": "lockfile/with_source", "File": "tests/manifest/with_source.mtm", "Type": "run", "CompilerArgs": ["--lock", "tests/lockfile/good.lock"], "ExpectOutput": "42"},
    {"Name": "lockfile/sl04_leading_zero", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "SkipCompiler": "self-hosted", "CompilerArgs": ["--lock", "tests/lockfile/sl04_leading_zero.lock"], "ExpectErrors": "sl04_leading_zero.lock: error: invalid package version '01.2.3'"},
    {"Name": "lockfile/sl04_bad_pre", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "SkipCompiler": "self-hosted", "CompilerArgs": ["--lock", "tests/lockfile/sl04_bad_pre.lock"], "ExpectErrors": "sl04_bad_pre.lock: error: invalid package version '1.2.3-alpha_1'"},
]

CLI_CASES = [
    {"Name": "lockfile/good", "Args": ["--lock", "tests/lockfile/good.lock"], "ExpectOutput": "version=1\npackage=acme.json 1.2.3 registry:acme.json sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"},
    {"Name": "lockfile/good_multi", "Args": ["--lock", "tests/lockfile/good_multi.lock"], "ExpectOutput": "version=1\npackage=core.lib 0.1.0 local:../core sha256:1111111111111111111111111111111111111111111111111111111111111111\npackage=util.lib 2.0.0-rc1 git:https://example.com/util.git#0123456789abcdef0123456789abcdef01234567 sha256:2222222222222222222222222222222222222222222222222222222222222222"},
    {"Name": "lockfile/empty", "Args": ["--lock", "tests/lockfile/empty.lock"], "ExpectOutput": "version=1"},
]

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category="Lock File")
    tr.run_cli_cases(res, CLI_CASES, comp, ROOT)
    tr.emit_suite_result(res)
