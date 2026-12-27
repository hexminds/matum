"""tests/checksum/test.py — package source-tree checksum (TC-0032 / T-16 ①d)."""
import os
import shutil
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {"Name": "checksum/missing_dir", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--checksum", "tests/checksum/no_such_dir"], "ExpectErrors": "error: cannot read directory 'tests/checksum/no_such_dir'"},
    {"Name": "checksum/not_a_dir", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--checksum", "tests/checksum/single/a.txt"], "ExpectErrors": "error: 'tests/checksum/single/a.txt' is not a directory"},
]

CLI_CASES = [
    {"Name": "checksum/tree", "Args": ["--checksum", "tests/checksum/tree"], "ExpectOutput": "sha256:c171ba76024282fb95a736e3bb3ade9c2b3a89da16865e67c6987ceed6a3af60"},
    {"Name": "checksum/single", "Args": ["--checksum", "tests/checksum/single"], "ExpectOutput": "sha256:a753b67c2b5c618c87fb544fcca325ccc77777132626e3f3214223c23123ac69"},
    {"Name": "checksum/hidden_only", "Args": ["--checksum", "tests/checksum/hidden_only"], "ExpectOutput": "sha256:e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"},
]

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category="Tree Checksum")
    tr.run_cli_cases(res, CLI_CASES, comp, ROOT)

    tmp = Path(tempfile.mkdtemp(prefix="matum_checksum_link_"))
    try:
        target = tmp / "target.txt"
        target.write_text("x", encoding="utf-8")
        link = tmp / "link.txt"
        link_made = False
        try:
            os.symlink(target, link)
            link_made = True
        except OSError:
            link_made = False
        if link_made:
            t0 = time.perf_counter()
            rc, out, _, _ = tr.run_cmd([comp, "--checksum", str(tmp)], cwd=ROOT)
            dur = int((time.perf_counter() - t0) * 1000)
            actual = out.replace("\r\n", "\n").strip()
            expect = "symbolic link 'link.txt' is not allowed in a package tree"
            ok = rc != 0 and (expect in actual)
            tr.add_custom_result(res, "checksum/symlink", "cli", f"error: {expect}", actual, ok,
                                 command=f"{comp} --checksum <tmp>", output="" if ok else actual, duration_ms=dur)
        else:
            print("  [SKIP] checksum/symlink (cannot create symbolic link in this environment)")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    tr.emit_suite_result(res)
