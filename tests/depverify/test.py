"""tests/depverify/test.py — manifest/lock consistency (TC-0033 / T-16 ①e)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {"Name": "depverify/missing_entry", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/depverify/missing_entry.toml", "--verify-lock", "tests/depverify/missing_entry.lock"], "ExpectErrors": "missing_entry.toml:5: error: dependency 'math' has no entry in the lock file (source 'local:../math')"},
    {"Name": "depverify/extra_entry", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/depverify/extra_entry.toml", "--verify-lock", "tests/depverify/extra_entry.lock"], "ExpectErrors": "extra_entry.lock:9: error: lock entry 'local:../math' is not required by the manifest"},
    {"Name": "depverify/version_mismatch", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/depverify/version_mismatch.toml", "--verify-lock", "tests/depverify/version_mismatch.lock"], "ExpectErrors": "version_mismatch.toml:5: error: dependency 'json' requires version '1.2.3' but the lock pins '1.2.4'"},
    {"Name": "depverify/dup_source", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/depverify/dup_source.toml", "--verify-lock", "tests/depverify/dup_source.lock"], "ExpectErrors": "dup_source.lock:9: error: two lock entries share source 'local:../math'"},
    {"Name": "depverify/range_mismatch", "SkipCompiler": "self-hosted", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/depverify/range_mismatch.toml", "--verify-lock", "tests/depverify/range_mismatch.lock"], "ExpectErrors": "range_mismatch.toml:5: error: locked version '2.0.0' for 'acme.json' does not satisfy constraint '^1.2.3'"},
    {"Name": "depverify/bad_spec", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/depverify/bad_spec.toml", "--verify-lock", "tests/depverify/bad_spec.lock"], "ExpectErrors": "bad_spec.toml:5: error: invalid dependency spec 'registry:v1' for alias 'json': registry id must be of the form owner.name"},
]

CLI_CASES = [
    {"Name": "depverify/closure_cross_root_cycle", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/fetch/closure_cycle.toml", "--verify-lock", "tests/depverify/closure/cycle.lock", "--registry", "tests/resolve/registry"], "ExpectError": "circular dependency detected: acme.cyca -> acme.cycb -> acme.cyca"},
    {"Name": "depverify/closure_version_mismatch", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/fetch/closure.toml", "--verify-lock", "tests/depverify/closure/registry_bad_version.lock", "--registry", "tests/resolve/registry"], "ExpectError": "locked version '2.0.0' for 'acme.json' does not satisfy constraint '^1.2.3'"},
    {"Name": "depverify/closure_registry", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/fetch/closure.toml", "--verify-lock", "tests/depverify/closure/registry.lock", "--registry", "tests/resolve/registry"], "ExpectOutput": "dep=app source=registry:acme.app version=1.0.0\ndep=json source=registry:acme.json version=1.9.0\nverified=2"},
    {"Name": "depverify/closure_ok", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/depverify/closure/matum.toml", "--verify-lock", "tests/depverify/closure/ok.lock"], "ExpectOutput": "dep=app source=local:./app version=-\ndep=leaf source=local:../leaf version=-\nverified=2"},
    {"Name": "depverify/closure_missing", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/depverify/closure/matum.toml", "--verify-lock", "tests/depverify/closure/missing.lock"], "ExpectError": "dependency 'leaf' has no entry in the lock file (source 'local:../leaf')"},
    {"Name": "depverify/closure_extra", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/depverify/closure/matum.toml", "--verify-lock", "tests/depverify/closure/extra.lock"], "ExpectError": "lock entry 'local:other' is not required by the manifest"},
    {"Name": "depverify/ok", "Args": ["--manifest", "tests/depverify/ok.toml", "--verify-lock", "tests/depverify/ok.lock"], "ExpectOutput": "dep=math source=local:../math version=-\ndep=json source=registry:acme.json version=1.2.3\nverified=2"},
    {"Name": "depverify/star", "Args": ["--manifest", "tests/depverify/star.toml", "--verify-lock", "tests/depverify/star.lock"], "ExpectOutput": "dep=json source=registry:acme.json version=1.9.0\nverified=1"},
    {"Name": "depverify/git_ok", "Args": ["--manifest", "tests/depverify/git_ok.toml", "--verify-lock", "tests/depverify/git_ok.lock"], "ExpectOutput": "dep=git source=git:https://example.com/a.git version=-\nverified=1"},
    {"Name": "depverify/range_ok", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/depverify/range_ok.toml", "--verify-lock", "tests/depverify/range_ok.lock"], "ExpectOutput": "dep=json source=registry:acme.json version=1.2.3\nverified=1"},
    {"Name": "depverify/requires_manifest", "Args": ["--verify-lock", "tests/depverify/ok.lock"], "ExpectError": "error: --verify-lock requires --manifest <file>"},
    {"Name": "depverify/sl08_lock_same_tuple_ok", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/depverify/sl08_lock_same_tuple.toml", "--verify-lock", "tests/depverify/sl08_lock_same_tuple.lock"], "ExpectOutput": "dep=pre source=registry:acme.prerange version=1.2.3-beta.1\nverified=1"},
    {"Name": "depverify/sl08_lock_other_tuple_rejected", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/depverify/sl08_lock_other_tuple.toml", "--verify-lock", "tests/depverify/sl08_lock_other_tuple.lock"], "ExpectError": "tests/depverify/sl08_lock_other_tuple.toml:5: error: locked version '1.9.0-beta.1' for 'acme.prerange' does not satisfy constraint '>=1.2.3-alpha.1<2.0.0'"},
]

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category="Manifest/Lock Verify")
    tr.run_cli_cases(res, CLI_CASES, comp, ROOT)
    tr.emit_suite_result(res)
