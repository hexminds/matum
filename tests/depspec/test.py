"""tests/depspec/test.py — dependency spec syntax & SemVer ranges (TC-0031 / TC-0136 / TC-0181)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectErrors': "unknown_scheme.toml:6: error: invalid dependency spec 'svn:trunk' for alias "
                  "'a': unknown scheme 'svn' (expected 'path:', 'registry:' or 'git:')",
  'CompilerArgs': ['--manifest', 'tests/depspec/unknown_scheme.toml', '--check-specs'],
  'Name': 'depspec/unknown_scheme',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "no_scheme.toml:6: error: invalid dependency spec '../math' for alias 'a': "
                  "missing scheme (expected 'path:', 'registry:' or 'git:')",
  'CompilerArgs': ['--manifest', 'tests/depspec/no_scheme.toml', '--check-specs'],
  'Name': 'depspec/no_scheme',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "upper_scheme.toml:6: error: invalid dependency spec 'Path:../math' for alias "
                  "'a': unknown scheme 'Path' (expected 'path:', 'registry:' or 'git:')",
  'CompilerArgs': ['--manifest', 'tests/depspec/upper_scheme.toml', '--check-specs'],
  'Name': 'depspec/upper_scheme',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "abs_path.toml:6: error: invalid dependency spec 'path:/usr/lib' for alias 'a': "
                  'path must be relative, not absolute',
  'CompilerArgs': ['--manifest', 'tests/depspec/abs_path.toml', '--check-specs'],
  'Name': 'depspec/abs_path',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "backslash.toml:6: error: invalid dependency spec 'path:C:\\src\\math' for alias "
                  "'a': path must not contain a backslash",
  'CompilerArgs': ['--manifest', 'tests/depspec/backslash.toml', '--check-specs'],
  'Name': 'depspec/backslash',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "path_hash.toml:6: error: invalid dependency spec 'path:../a#b' for alias 'a': "
                  "path must not contain '#'",
  'CompilerArgs': ['--manifest', 'tests/depspec/path_hash.toml', '--check-specs'],
  'Name': 'depspec/path_hash',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "path_empty.toml:6: error: invalid dependency spec 'path:' for alias 'a': path "
                  'must not be empty',
  'CompilerArgs': ['--manifest', 'tests/depspec/path_empty.toml', '--check-specs'],
  'Name': 'depspec/path_empty',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "registry_single.toml:6: error: invalid dependency spec 'registry:v1' for alias "
                  "'a': registry id must be of the form owner.name",
  'CompilerArgs': ['--manifest', 'tests/depspec/registry_single.toml', '--check-specs'],
  'Name': 'depspec/registry_single',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'CompilerArgs': ['--manifest', 'tests/depspec/registry_range_build.toml', '--check-specs'],
  'Name': 'depspec/registry_range_build',
  'SkipCompiler': 'self-hosted',
  'ExpectErrors': 'registry_range_build.toml:6: error: invalid dependency spec '
                  "'registry:acme.json@1.2.3+build' for alias 'a': registry version range is "
                  "invalid: build metadata ('+') is not supported",
  'Type': 'compile_error',
  'File': 'tests/manifest/empty.mtm'},
 {'CompilerArgs': ['--manifest', 'tests/depspec/registry_range_partial.toml', '--check-specs'],
  'Name': 'depspec/registry_range_partial',
  'SkipCompiler': 'self-hosted',
  'ExpectErrors': 'registry_range_partial.toml:6: error: invalid dependency spec '
                  "'registry:acme.json@>=1.2' for alias 'a': registry version range is invalid: "
                  'expected three-part version MAJOR.MINOR.PATCH',
  'Type': 'compile_error',
  'File': 'tests/manifest/empty.mtm'},
 {'CompilerArgs': ['--manifest', 'tests/depspec/registry_range_bad_op.toml', '--check-specs'],
  'Name': 'depspec/registry_range_bad_op',
  'SkipCompiler': 'self-hosted',
  'ExpectErrors': 'registry_range_bad_op.toml:6: error: invalid dependency spec '
                  "'registry:acme.json@^^1.2.3' for alias 'a': registry version range is invalid: "
                  'expected a version like 1.2.3',
  'Type': 'compile_error',
  'File': 'tests/manifest/empty.mtm'},
 {'CompilerArgs': ['--manifest', 'tests/depspec/registry_range_dangling.toml', '--check-specs'],
  'Name': 'depspec/registry_range_dangling',
  'SkipCompiler': 'self-hosted',
  'ExpectErrors': 'registry_range_dangling.toml:6: error: invalid dependency spec '
                  "'registry:acme.json@>=1.2.3<' for alias 'a': registry version range is invalid: "
                  'expected a version like 1.2.3',
  'Type': 'compile_error',
  'File': 'tests/manifest/empty.mtm'},
 {'CompilerArgs': ['--manifest', 'tests/depspec/registry_two_part.toml', '--check-specs'],
  'Name': 'depspec/registry_two_part',
  'SkipCompiler': 'self-hosted',
  'ExpectErrors': 'registry_two_part.toml:6: error: invalid dependency spec '
                  "'registry:acme.json@1.2' for alias 'a': registry version range is invalid: "
                  'expected three-part version MAJOR.MINOR.PATCH',
  'Type': 'compile_error',
  'File': 'tests/manifest/empty.mtm'},
 {'ExpectErrors': 'registry_at_twice.toml:6: error: invalid dependency spec '
                  "'registry:acme.json@1.2.3@x' for alias 'a': registry spec must not contain more "
                  "than one '@'",
  'CompilerArgs': ['--manifest', 'tests/depspec/registry_at_twice.toml', '--check-specs'],
  'Name': 'depspec/registry_at_twice',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "git_ssh.toml:6: error: invalid dependency spec 'git:ssh://example.com/a.git' "
                  "for alias 'a': git url must start with https://",
  'CompilerArgs': ['--manifest', 'tests/depspec/git_ssh.toml', '--check-specs'],
  'Name': 'depspec/git_ssh',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'git_userinfo.toml:6: error: invalid dependency spec '
                  "'git:https://u:p@example.com/a.git' for alias 'a': git url must not contain "
                  'userinfo',
  'CompilerArgs': ['--manifest', 'tests/depspec/git_userinfo.toml', '--check-specs'],
  'Name': 'depspec/git_userinfo',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'git_short_rev.toml:6: error: invalid dependency spec '
                  "'git:https://example.com/a.git#abc' for alias 'a': git revision must be 7 to 40 "
                  'hex digits',
  'CompilerArgs': ['--manifest', 'tests/depspec/git_short_rev.toml', '--check-specs'],
  'Name': 'depspec/git_short_rev',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'git_non_hex.toml:6: error: invalid dependency spec '
                  "'git:https://example.com/a.git#zzzzzzz' for alias 'a': git revision must be 7 "
                  'to 40 hex digits',
  'CompilerArgs': ['--manifest', 'tests/depspec/git_non_hex.toml', '--check-specs'],
  'Name': 'depspec/git_non_hex',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "space.toml:6: error: invalid dependency spec 'path:../a b' for alias 'a': spec "
                  'must be ASCII without spaces or tabs',
  'CompilerArgs': ['--manifest', 'tests/depspec/space.toml', '--check-specs'],
  'Name': 'depspec/space',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "empty_spec.toml:6: error: invalid dependency spec '' for alias 'a': empty spec "
                  "(expected 'path:', 'registry:' or 'git:')",
  'CompilerArgs': ['--manifest', 'tests/depspec/empty_spec.toml', '--check-specs'],
  'Name': 'depspec/empty_spec',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "with_deps.toml:6: error: invalid dependency spec 'registry:v1' for alias "
                  "'json': registry id must be of the form owner.name",
  'CompilerArgs': ['--manifest', 'tests/manifest/with_deps.toml', '--check-specs'],
  'Name': 'depspec/two_phase_boundary',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'CompilerArgs': ['--manifest', 'tests/depspec/sl02_leading_zero.toml', '--check-specs'],
  'Name': 'depspec/sl02_leading_zero',
  'SkipCompiler': 'self-hosted',
  'ExpectErrors': 'sl02_leading_zero.toml:6: error: invalid dependency spec '
                  "'registry:acme.json@01.2.3' for alias 'a': registry version range is invalid: "
                  'version numbers must not have leading zeros',
  'Type': 'compile_error',
  'File': 'tests/manifest/empty.mtm'},
 {'CompilerArgs': ['--manifest', 'tests/depspec/sl02_leading_zero_range.toml', '--check-specs'],
  'Name': 'depspec/sl02_leading_zero_range',
  'SkipCompiler': 'self-hosted',
  'ExpectErrors': 'sl02_leading_zero_range.toml:6: error: invalid dependency spec '
                  "'registry:acme.json@^01.2.3' for alias 'a': registry version range is invalid: "
                  'version numbers must not have leading zeros',
  'Type': 'compile_error',
  'File': 'tests/manifest/empty.mtm'},
 {'CompilerArgs': ['--manifest', 'tests/depspec/sl02_overflow.toml', '--check-specs'],
  'Name': 'depspec/sl02_overflow',
  'SkipCompiler': 'self-hosted',
  'ExpectErrors': 'sl02_overflow.toml:6: error: invalid dependency spec '
                  "'registry:acme.json@999999999999.0.0' for alias 'a': registry version range is "
                  'invalid: version number is out of range',
  'Type': 'compile_error',
  'File': 'tests/manifest/empty.mtm'},
 {'CompilerArgs': ['--manifest', 'tests/depspec/sl02_caret_overflow.toml', '--check-specs'],
  'Name': 'depspec/sl02_caret_overflow',
  'SkipCompiler': 'self-hosted',
  'ExpectErrors': 'sl02_caret_overflow.toml:6: error: invalid dependency spec '
                  "'registry:acme.json@^4294967295.0.0' for alias 'a': registry version range is "
                  'invalid: version range upper bound overflow',
  'Type': 'compile_error',
  'File': 'tests/manifest/empty.mtm'},
 {'CompilerArgs': ['--manifest', 'tests/depspec/sl02_tilde_overflow.toml', '--check-specs'],
  'Name': 'depspec/sl02_tilde_overflow',
  'SkipCompiler': 'self-hosted',
  'ExpectErrors': 'sl02_tilde_overflow.toml:6: error: invalid dependency spec '
                  "'registry:acme.json@~0.4294967295.0' for alias 'a': registry version range is "
                  'invalid: version range upper bound overflow',
  'Type': 'compile_error',
  'File': 'tests/manifest/empty.mtm'},
 {'CompilerArgs': ['--manifest', 'tests/depspec/sl12_reject_neq.toml', '--check-specs'],
  'Name': 'depspec/sl12_reject_neq',
  'SkipCompiler': 'self-hosted',
  'ExpectErrors': 'sl12_reject_neq.toml:6: error: invalid dependency spec '
                  "'registry:acme.json@!=1.2.3' for alias 'a': registry version range is invalid: "
                  'expected a version like 1.2.3',
  'Type': 'compile_error',
  'File': 'tests/manifest/empty.mtm'},
 {'CompilerArgs': ['--manifest', 'tests/depspec/sl12_reject_comma.toml', '--check-specs'],
  'Name': 'depspec/sl12_reject_comma',
  'SkipCompiler': 'self-hosted',
  'ExpectErrors': 'sl12_reject_comma.toml:6: error: invalid dependency spec '
                  "'registry:acme.json@>=1.0.0,<2.0.0' for alias 'a': registry version range is "
                  'invalid: expected a version like 1.2.3',
  'Type': 'compile_error',
  'File': 'tests/manifest/empty.mtm'},
 {'CompilerArgs': ['--manifest', 'tests/depspec/sl12_reject_range_space.toml', '--check-specs'],
  'Name': 'depspec/sl12_reject_range_space',
  'SkipCompiler': 'self-hosted',
  'ExpectErrors': 'spec must be ASCII without spaces or tabs',
  'Type': 'compile_error',
  'File': 'tests/manifest/empty.mtm'}]

CLI_CASES = [{'Args': ['--manifest', 'tests/depspec/path_rel.toml', '--check-specs'],
  'ExpectOutput': 'spec=a scheme=path target=../math version=- rev=-',
  'Name': 'depspec/path_rel'},
 {'Args': ['--manifest', 'tests/depspec/registry_pin.toml', '--check-specs'],
  'ExpectOutput': 'spec=a scheme=registry target=acme.json version=1.2.3 rev=-',
  'Name': 'depspec/registry_pin'},
 {'Args': ['--manifest', 'tests/depspec/registry_star.toml', '--check-specs'],
  'ExpectOutput': 'spec=a scheme=registry target=acme.json version=* rev=-',
  'Name': 'depspec/registry_star'},
 {'Args': ['--manifest', 'tests/depspec/registry_range.toml', '--check-specs'],
  'ExpectOutput': 'spec=a scheme=registry target=acme.json version=^1.2.3 rev=-\n'
                  'range=a req=^1.2.3 expanded=>=1.2.3,<2.0.0',
  'Name': 'depspec/registry_range',
  'SkipCompiler': 'self-hosted'},
 {'Args': ['--manifest', 'tests/depspec/registry_range_caret_zero.toml', '--check-specs'],
  'ExpectOutput': 'spec=a scheme=registry target=acme.json version=^0.2.3 rev=-\n'
                  'range=a req=^0.2.3 expanded=>=0.2.3,<0.3.0',
  'Name': 'depspec/registry_range_caret_zero',
  'SkipCompiler': 'self-hosted'},
 {'Args': ['--manifest', 'tests/depspec/registry_range_caret_zz.toml', '--check-specs'],
  'ExpectOutput': 'spec=a scheme=registry target=acme.json version=^0.0.3 rev=-\n'
                  'range=a req=^0.0.3 expanded==0.0.3',
  'Name': 'depspec/registry_range_caret_zz',
  'SkipCompiler': 'self-hosted'},
 {'Args': ['--manifest', 'tests/depspec/registry_range_tilde.toml', '--check-specs'],
  'ExpectOutput': 'spec=a scheme=registry target=acme.json version=~1.2.3 rev=-\n'
                  'range=a req=~1.2.3 expanded=>=1.2.3,<1.3.0',
  'Name': 'depspec/registry_range_tilde',
  'SkipCompiler': 'self-hosted'},
 {'Args': ['--manifest', 'tests/depspec/registry_range_union.toml', '--check-specs'],
  'ExpectOutput': 'spec=a scheme=registry target=acme.json version=^1.0.0||^2.0.0 rev=-\n'
                  'range=a req=^1.0.0||^2.0.0 expanded=>=1.0.0,<2.0.0||>=2.0.0,<3.0.0',
  'Name': 'depspec/registry_range_union',
  'SkipCompiler': 'self-hosted'},
 {'Args': ['--manifest', 'tests/depspec/registry_range_explicit.toml', '--check-specs'],
  'ExpectOutput': 'spec=a scheme=registry target=acme.json version=>=1.2.3<2.0.0 rev=-\n'
                  'range=a req=>=1.2.3<2.0.0 expanded=>=1.2.3,<2.0.0',
  'Name': 'depspec/registry_range_explicit',
  'SkipCompiler': 'self-hosted'},
 {'Args': ['--manifest', 'tests/depspec/git_short.toml', '--check-specs'],
  'ExpectOutput': 'spec=a scheme=git target=https://example.com/a.git version=- rev=3f2a1b9',
  'Name': 'depspec/git_short'},
 {'Args': ['--manifest', 'tests/depspec/multi.toml', '--check-specs'],
  'ExpectOutput': 'spec=m scheme=path target=../math version=- rev=-\n'
                  'spec=j scheme=registry target=acme.json version=1.2.3 rev=-\n'
                  'spec=g scheme=git target=https://example.com/a.git version=- rev=3f2a1b9',
  'Name': 'depspec/multi'},
 {'Args': ['--check-specs'],
  'Name': 'depspec/requires_manifest',
  'ExpectError': 'error: --check-specs requires --manifest <file>'},
 {'Args': ['--manifest', 'tests/depspec/sl12_tilde_zero_zero.toml', '--check-specs'],
  'ExpectOutput': 'spec=a scheme=registry target=acme.json version=~0.0.3 rev=-\n'
                  'range=a req=~0.0.3 expanded=>=0.0.3,<0.1.0',
  'Name': 'depspec/sl12_tilde_zero_zero',
  'SkipCompiler': 'self-hosted'},
 {'Args': ['--manifest', 'tests/depspec/sl12_explicit_eq.toml', '--check-specs'],
  'ExpectOutput': 'spec=a scheme=registry target=acme.json version==1.2.3 rev=-\n'
                  'range=a req==1.2.3 expanded==1.2.3',
  'Name': 'depspec/sl12_explicit_eq',
  'SkipCompiler': 'self-hosted'},
 {'Args': ['--manifest', 'tests/depspec/sl12_multi_union.toml', '--check-specs'],
  'ExpectOutput': 'spec=a scheme=registry target=acme.json version=>=1.0.0<1.5.0||>=2.0.0<3.0.0 '
                  'rev=-\n'
                  'range=a req=>=1.0.0<1.5.0||>=2.0.0<3.0.0 '
                  'expanded=>=1.0.0,<1.5.0||>=2.0.0,<3.0.0',
  'Name': 'depspec/sl12_multi_union',
  'SkipCompiler': 'self-hosted'}]

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category='Dependency Spec')
    tr.run_cli_cases(res, CLI_CASES, comp, ROOT)
    tr.emit_suite_result(res)
