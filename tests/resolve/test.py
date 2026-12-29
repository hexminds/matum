"""tests/resolve/test.py — version solver & --resolve read-only output (TC-0137 / TC-0138 / TC-0181)."""
import re
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectErrors': "tests/resolve/star_no_lock.toml:5: error: cannot resolve version '*' without a "
                  "lock entry for 'acme.json'",
  'CompilerArgs': ['--manifest',
                   'tests/resolve/star_no_lock.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/star_no_lock',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "tests/resolve/conflict.toml:5: error: no candidate version for 'acme.json' "
                  "satisfies '^3.0.0'",
  'CompilerArgs': ['--manifest',
                   'tests/resolve/conflict.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/conflict',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "tests/resolve/group_conflict.toml:5: error: version conflict for 'acme.json': "
                  'constraints [^1.2.3, ^2.0.0] have no common candidate',
  'CompilerArgs': ['--manifest',
                   'tests/resolve/group_conflict.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/group_conflict',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "tests/resolve/lock_stale.toml:5: error: locked version '2.0.0' for 'acme.json' "
                  "does not satisfy constraint '^1.2.3'",
  'CompilerArgs': ['--manifest',
                   'tests/resolve/lock_stale.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry',
                   '--lock',
                   'tests/resolve/lock_stale.lock'],
  'Name': 'resolve/lock_stale',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'tests/resolve/no_published.toml:5: error: no published version found for '
                  "'acme.none'",
  'CompilerArgs': ['--manifest',
                   'tests/resolve/no_published.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/no_published',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'tests/resolve/registry/acme.cycb/1.0.0/matum.toml:5: error: circular dependency '
                  'detected: acme.cyca -> acme.cycb -> acme.cyca',
  'CompilerArgs': ['--manifest',
                   'tests/resolve/closure_cycle_root.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/closure_circular',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'tests/resolve/registry/acme.wrongid/1.0.0/matum.toml:3: error: referenced '
                  "package id 'acme.wrongid' does not match manifest id 'acme.other' "
                  '(tests/resolve/registry/acme.wrongid/1.0.0/matum.toml:3)',
  'CompilerArgs': ['--manifest',
                   'tests/resolve/closure_wrongid_root.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/closure_id_mismatch',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'tests/resolve/registry/acme.badver/1.0.0/matum.toml:4: error: manifest version '
                  "'9.9.9' does not match resolved version '1.0.0' for 'acme.badver' "
                  '(tests/resolve/registry/acme.badver/1.0.0/matum.toml:4)',
  'CompilerArgs': ['--manifest',
                   'tests/resolve/closure_badver_root.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/closure_version_mismatch',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "tests/resolve/closure_multisource_root.toml:5: error: package 'acme.lib' is "
                  "resolved from multiple sources: 'local:closure/lib' vs 'registry:acme.lib'",
  'CompilerArgs': ['--manifest',
                   'tests/resolve/closure_multisource_root.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/closure_multi_source',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'tests/resolve/registry/acme.conflict/1.0.0/matum.toml:5: error: version '
                  "conflict for 'acme.json': constraints [1.9.0, ^2.0.0] have no common candidate\n"
                  'tests/resolve/registry/acme.conflict/1.0.0/matum.toml:5: error: required by '
                  'json (tests/resolve/closure_conflict_root.toml:5), acme.conflict '
                  '(tests/resolve/registry/acme.conflict/1.0.0/matum.toml:5)',
  'CompilerArgs': ['--manifest',
                   'tests/resolve/closure_conflict_root.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/closure_cross_layer_conflict',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "tests/resolve/conflict.toml:5: error: no candidate version for 'acme.json' "
                  "satisfies '^3.0.0'; candidates: [1.2.3, 1.2.9, 1.3.0-alpha, 1.9.0, 2.0.0]",
  'CompilerArgs': ['--manifest',
                   'tests/resolve/conflict.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/sl03_no_candidate_lists_candidates',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "tests/resolve/group_conflict.toml:5: error: version conflict for 'acme.json': "
                  'constraints [^1.2.3, ^2.0.0] have no common candidate; candidates: [1.2.3, '
                  '1.2.9, 1.3.0-alpha, 1.9.0, 2.0.0]',
  'CompilerArgs': ['--manifest',
                   'tests/resolve/group_conflict.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/sl03_version_conflict_lists_candidates',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'tests/resolve/sl03_no_published.toml:5: error: no published version found for '
                  "'acme.nopub'; visible entries: [latest, tmp]",
  'CompilerArgs': ['--manifest',
                   'tests/resolve/sl03_no_published.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/sl03_no_published_lists_visible',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "two lock entries share source 'registry:acme.json'",
  'CompilerArgs': ['--manifest',
                   'tests/resolve/sl05_dup_source.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry',
                   '--lock',
                   'tests/resolve/sl05_dup_source.lock'],
  'Name': 'resolve/sl05_dup_source_resolve',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'sl05_dup_source.lock:9: error: two lock entries share source '
                  "'registry:acme.json'",
  'CompilerArgs': ['--manifest',
                   'tests/resolve/sl05_dup_source.toml',
                   '--verify-lock',
                   'tests/resolve/sl05_dup_source.lock',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/sl05_dup_source_verify',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'tests/resolve/sl10_long_prerelease.toml:5: error: no candidate version for '
                  "'acme.preord4' satisfies '>=1.0.0-100",
  'CompilerArgs': ['--manifest',
                   'tests/resolve/sl10_long_prerelease.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/sl10_long_prerelease_reject',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'tests/resolve/bug046_overlong_lock_version.toml:5: error: version string for '
                  "'acme.json' is too long (1108 bytes, limit 1023 bytes)",
  'CompilerArgs': ['--manifest',
                   'tests/resolve/bug046_overlong_lock_version.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry',
                   '--lock',
                   'tests/resolve/bug046_overlong_lock_version.lock'],
  'Name': 'resolve/bug046_overlong_lock_version',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'tests/resolve/bug046_longver_pkg/matum.toml:4: error: version string for '
                  "'acme.longver' is too long (1108 bytes, limit 1023 bytes)",
  'CompilerArgs': ['--manifest',
                   'tests/resolve/bug046_long_manifest_root.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/bug046_long_manifest_version',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "tests/resolve/tc0146_path_too_long.toml:5: error: dependency path for 'lib' is "
                  'too long (300 bytes, limit 255 bytes)',
  'CompilerArgs': ['--manifest',
                   'tests/resolve/tc0146_path_too_long.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/tc0146_path_too_long',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "tests/resolve/tc0146_git_url_too_long.toml:5: error: git url for 'lib' is too "
                  'long (308 bytes, limit 255 bytes)',
  'CompilerArgs': ['--manifest',
                   'tests/resolve/tc0146_git_url_too_long.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/tc0146_git_url_too_long',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "tests/resolve/tc0146_longid_pkg/matum.toml:3: error: package id for 'lib' is "
                  'too long (305 bytes, limit 255 bytes)',
  'CompilerArgs': ['--manifest',
                   'tests/resolve/tc0146_manifest_id_too_long.toml',
                   '--resolve',
                   '--registry',
                   'tests/resolve/registry'],
  'Name': 'resolve/tc0146_manifest_id_too_long',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'tests/resolve/tc0146_package_path_too_long.toml:5: error: package path for '
                  "'a.bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb' "
                  'is too long (2090 bytes, limit 2047 bytes)',
  'CompilerArgs': ['--manifest',
                   'tests/resolve/tc0146_package_path_too_long.toml',
                   '--resolve',
                   '--registry',
                   'rrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrr',
                   '--lock',
                   'tests/resolve/tc0146_package_path_too_long.lock'],
  'Name': 'resolve/tc0146_package_path_too_long',
  'File': 'tests/manifest/empty.mtm',
  'Type': 'compile_error'}]

CLI_CASES = [{'Args': ['--manifest',
           'tests/resolve/lock_priority.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry',
           '--lock',
           'tests/resolve/lock_priority.lock'],
  'ExpectOutput': 'resolved=json id=acme.json version=1.2.3 source=registry:acme.json '
                  'checksum=sha256:e91e03f23dc5b70cecec5537ceadee20f6c7c04dd8281697084ce88b67eb8db6\n'
                  'resolved=1',
  'Name': 'resolve/lock_priority'},
 {'Args': ['--manifest',
           'tests/resolve/star_locked.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry',
           '--lock',
           'tests/resolve/star_locked.lock'],
  'ExpectOutput': 'resolved=json id=acme.json version=1.2.3 source=registry:acme.json '
                  'checksum=sha256:e91e03f23dc5b70cecec5537ceadee20f6c7c04dd8281697084ce88b67eb8db6\n'
                  'resolved=1',
  'Name': 'resolve/star_locked'},
 {'Args': ['--manifest',
           'tests/resolve/caret_highest.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'ExpectOutput': 'resolved=json id=acme.json version=1.9.0 source=registry:acme.json '
                  'checksum=sha256:17fc5f28c3bb907872446f0e5d51f42229b5322411d4439a4bf6de174d435501\n'
                  'resolved=1',
  'Name': 'resolve/caret_highest'},
 {'Args': ['--manifest',
           'tests/resolve/prerelease.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'ExpectOutput': 'resolved=json id=acme.pre version=1.2.9 source=registry:acme.pre '
                  'checksum=sha256:116338e8e7a51c388c6b8047427f218a290245a7b0fe865e1b28aa660a89daf6\n'
                  'resolved=1',
  'Name': 'resolve/prerelease_not_selected'},
 {'Args': ['--manifest',
           'tests/resolve/ignores_non_version.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'ExpectOutput': 'resolved=json id=acme.json version=1.9.0 source=registry:acme.json '
                  'checksum=sha256:17fc5f28c3bb907872446f0e5d51f42229b5322411d4439a4bf6de174d435501\n'
                  'resolved=1',
  'Name': 'resolve/ignores_non_version_dirs'},
 {'Args': ['--manifest',
           'tests/resolve/caret_highest.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'AssertSameTwice': True,
  'ExpectOutput': 'resolved=json id=acme.json version=1.9.0 source=registry:acme.json '
                  'checksum=sha256:17fc5f28c3bb907872446f0e5d51f42229b5322411d4439a4bf6de174d435501\n'
                  'resolved=1',
  'Name': 'resolve/deterministic_order'},
 {'Args': ['--resolve'],
  'Name': 'resolve/requires_manifest',
  'ExpectError': 'error: --resolve requires --manifest <file>'},
 {'Args': ['--manifest',
           'tests/resolve/closure_root.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'ExpectOutput': 'resolved=app id=acme.app version=1.0.0 source=registry:acme.app '
                  'checksum=sha256:6e8facf3207f41cda6e2a91453ec81ff64cd79e22d9da305e1fbcd9962b9ac52\n'
                  'resolved=acme.app id=acme.json version=1.9.0 source=registry:acme.json '
                  'checksum=sha256:17fc5f28c3bb907872446f0e5d51f42229b5322411d4439a4bf6de174d435501\n'
                  'resolved=2',
  'Name': 'resolve/closure_transitive'},
 {'Args': ['--manifest',
           'tests/resolve/closure_path_root.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'ExpectOutput': 'resolved=lib id=acme.lib version=2.0.0 source=local:closure/lib '
                  'checksum=sha256:f25625c7aac2e0452cd7d15e9dca021738451857c1596ce55a1e40317b416dfa\n'
                  'resolved=acme.lib id=acme.json version=1.9.0 source=registry:acme.json '
                  'checksum=sha256:17fc5f28c3bb907872446f0e5d51f42229b5322411d4439a4bf6de174d435501\n'
                  'resolved=2',
  'Name': 'resolve/closure_path_manifest'},
 {'Args': ['--manifest',
           'tests/resolve/closure_merge_root.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'ExpectOutput': 'resolved=p1 id=acme.app version=1.0.0 source=registry:acme.app '
                  'checksum=sha256:6e8facf3207f41cda6e2a91453ec81ff64cd79e22d9da305e1fbcd9962b9ac52\n'
                  'resolved=p2 id=acme.app2 version=1.0.0 source=registry:acme.app2 '
                  'checksum=sha256:c5354db76f0f928520aaa67d008657b6c1b2f59b0e9558cebf8aecd59c896287\n'
                  'resolved=acme.app id=acme.json version=1.2.9 source=registry:acme.json '
                  'checksum=sha256:20c6ad8090280ae9b42ff9c54aaea0a583a8c189541e0b6f009cf50cd6448001\n'
                  'resolved=3',
  'Name': 'resolve/closure_same_layer_merge'},
 {'Args': ['--manifest',
           'tests/resolve/sl01_diff_digit_alnum.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'ExpectOutput': 'resolved=json id=acme.preord version=1.0.0-2a source=registry:acme.preord '
                  'checksum=sha256:e1471b77bb5ff66c27f9349e2ba97827605ed7aa001a7e2a60a92bc118b49820\n'
                  'resolved=1',
  'Name': 'resolve/sl01_diff_digit_alnum'},
 {'Args': ['--manifest',
           'tests/resolve/sl01_leading_zero_ident.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'ExpectOutput': 'resolved=json id=acme.preord2 version=1.0.0-01a source=registry:acme.preord2 '
                  'checksum=sha256:0e4d30b0ace8acbc8db3591cff1a87d17a770d0d78e519b67fcca1eb1c6035cf\n'
                  'resolved=1',
  'Name': 'resolve/sl01_leading_zero_ident'},
 {'Args': ['--manifest',
           'tests/resolve/sl01_alpha_after_num.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'ExpectOutput': 'resolved=json id=acme.preord3 version=1.0.0-alpha source=registry:acme.preord3 '
                  'checksum=sha256:eab685e8d8bb3024e9a6f31dac09e9e326d5836bc80ff090d95b40c1c0f88b4b\n'
                  'resolved=1',
  'Name': 'resolve/sl01_alpha_after_num'},
 {'Args': ['--manifest',
           'tests/resolve/sl10_long_prerelease_accept.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'ExpectOutput': 'resolved=json id=acme.preord4 version=1.0.0-10 source=registry:acme.preord4 '
                  'checksum=sha256:cf7abc51eae2453a9aeec34a21c9f4315975fd1a6e04d4fff4a01a9df42ec691\n'
                  'resolved=1',
  'Name': 'resolve/sl10_long_prerelease_accept'},
 {'Args': ['--manifest',
           'tests/resolve/bug046_long_lock_version.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry',
           '--lock',
           'tests/resolve/bug046_long_lock_version.lock'],
  'ExpectOutput': 'resolved=json id=acme.json '
                  'version=1.0.0-0a000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000 '
                  'source=registry:acme.json '
                  'checksum=sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\n'
                  'resolved=1',
  'Name': 'resolve/bug046_long_lock_version'},
 {'Args': ['--manifest',
           'tests/resolve/sl08_scope_same_tuple_winner.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'ExpectOutput': 'resolved=json id=acme.prerange version=1.2.3 source=registry:acme.prerange '
                  'checksum=sha256:ff9fd363a784c3e84323bba9ecc5dea043527f998e44fa378f09ad651429f514\n'
                  'resolved=1',
  'Name': 'resolve/sl08_scope_same_tuple_winner'},
 {'Args': ['--manifest',
           'tests/resolve/sl08_scope_same_tuple_prerelease.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'ExpectOutput': 'resolved=json id=acme.prerange version=1.2.3-beta.1 source=registry:acme.prerange '
                  'checksum=sha256:301c51fbedebb57b13e1e6fb1d0304f16cd2556792f8e5dece8723f8b3e295f8\n'
                  'resolved=1',
  'Name': 'resolve/sl08_scope_same_tuple_prerelease'},
 {'Args': ['--manifest',
           'tests/resolve/sl08_scope_other_tuple_no_candidate.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'ExpectError': 'tests/resolve/sl08_scope_other_tuple_no_candidate.toml:5: error: '
                 "no candidate version for 'acme.prerange' satisfies '>=1.2.5-alpha.1<2.0.0'; "
                 'candidates: [1.2.3, 1.2.3-alpha.1, 1.2.3-alpha.2, 1.2.3-beta.1, 1.2.4-alpha.1, 1.9.0-beta.1]',
  'Name': 'resolve/sl08_scope_other_tuple_no_candidate'},
 {'Args': ['--manifest',
           'tests/resolve/sl08_scope_union_clause.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'ExpectOutput': 'resolved=json id=acme.prerange version=1.9.0-beta.1 source=registry:acme.prerange '
                  'checksum=sha256:1a787c026f9d2a1eb322c0531e3986a9eb33d403a3a39ae24d9990eb90ee5c99\n'
                  'resolved=1',
  'Name': 'resolve/sl08_scope_union_clause'},
 {'Args': ['--manifest',
           'tests/resolve/sl08_scope_caret_prerelease.toml',
           '--resolve',
           '--registry',
           'tests/resolve/registry'],
  'ExpectOutput': 'resolved=json id=acme.prerange version=1.2.3 source=registry:acme.prerange '
                  'checksum=sha256:ff9fd363a784c3e84323bba9ecc5dea043527f998e44fa378f09ad651429f514\n'
                  'resolved=1',
  'Name': 'resolve/sl08_scope_caret_prerelease'}]

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    if re.search(r"l2_stage3", comp, re.IGNORECASE):
        print("  [SKIP] resolve (C11 driver-only: l2_stage3 skipped)")
        tr.emit_suite_result({"Passed": 0, "Failed": 0, "Total": 0, "Results": []})
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category='Resolve')
    tr.run_cli_cases(res, CLI_CASES, comp, ROOT)
    reg = "tests/resolve/registry"
    sum190 = "sha256:17fc5f28c3bb907872446f0e5d51f42229b5322411d4439a4bf6de174d435501"
    t0 = time.perf_counter()
    git_work = Path(res["WorkDir"]) / "gitcase"
    git_pkg_dir = git_work / ".matum" / "deps" / "git-039041450758398f"
    git_pkg_dir.mkdir(parents=True, exist_ok=True)
    (git_work / "matum.toml").write_text(
        '[package]\nname = "app"\nid = "demo.app"\nversion = "0.1.0"\n'
        'dependencies = { g = "git:https://example.com/g.git#0123456789abcdef0123456789abcdef01234567" }',
        encoding="utf-8", newline="\n"
    )
    (git_pkg_dir / "matum.toml").write_text(
        '[package]\nname = "gitpkg"\nid = "acme.gitpkg"\nversion = "1.0.0"\n'
        'dependencies = { json = "registry:acme.json@^1.2.3" }',
        encoding="utf-8", newline="\n"
    )
    g_rc, g_out, _, _ = tr.run_cmd([comp, "--manifest", str(git_work / "matum.toml"), "--resolve", "--registry", reg], cwd=ROOT)
    g_actual = g_out.replace("\r\n", "\n").strip()
    g_expect = f"resolved=g id=acme.gitpkg version=1.0.0 source=git:https://example.com/g.git checksum=-\nresolved=acme.gitpkg id=acme.json version=1.9.0 source=registry:acme.json checksum={sum190}\nresolved=2"
    tr.add_custom_result(res, "resolve/closure_git_manifest", "cli", g_expect.replace("\n", "\\n"), f"{g_actual} (exit={g_rc})", g_rc == 0 and g_actual == g_expect, command=f"{comp} --manifest <tmp>/gitcase/matum.toml --resolve --registry {reg}", output="" if (g_rc == 0 and g_actual == g_expect) else g_actual, duration_ms=int((time.perf_counter()-t0)*1000))
    t0 = time.perf_counter()
    wn_manifest = ROOT / "tests/resolve/caret_highest.toml"
    wn_lock = ROOT / "tests/resolve/matum.lock"
    wn_lock.unlink(missing_ok=True)
    before = wn_manifest.read_bytes()
    w_rc, w_out, _, _ = tr.run_cmd([comp, "--manifest", "tests/resolve/caret_highest.toml", "--resolve", "--registry", reg], cwd=ROOT)
    w_actual = w_out.replace("\r\n", "\n").strip()
    after = wn_manifest.read_bytes()
    w_lock_created = wn_lock.exists()
    w_expect = f"resolved=json id=acme.json version=1.9.0 source=registry:acme.json checksum={sum190}\nresolved=1"
    w_ok = w_rc == 0 and w_actual == w_expect and (not w_lock_created) and (before == after)
    tr.add_custom_result(res, "resolve/writes_nothing", "cli", w_expect.replace("\n", "\\n"), f"{w_actual} (lock_created={w_lock_created} exit={w_rc})", w_ok, command=f"{comp} --manifest tests/resolve/caret_highest.toml --resolve --registry {reg}", output="" if w_ok else w_actual, duration_ms=int((time.perf_counter()-t0)*1000))
    tr.emit_suite_result(res)
