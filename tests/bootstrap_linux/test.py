#!/usr/bin/env python3
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
BOOTSTRAP = ROOT / "tools" / "bootstrap.py"
BOOT_DIR = ROOT / "bootstrap"


def run_bootstrap(*args: str) -> str:
    result = subprocess.run(
        [sys.executable, str(BOOTSTRAP), "--mode", "all", *args],
        cwd=ROOT,
        capture_output=True,
        text=True,
        check=False,
    )
    output = result.stdout + result.stderr
    if result.returncode != 0:
        raise AssertionError(f"bootstrap failed with {result.returncode}:\n{output}")
    for marker in ("L1 BOOTSTRAP FIXED-POINT OK", "L2 BOOTSTRAP FIXED-POINT OK"):
        if marker not in output:
            raise AssertionError(f"missing {marker!r} in bootstrap output:\n{output}")
    return output


def assert_dialect_output(expected_default_rel: bool) -> None:
    for path in (BOOT_DIR / "stage1.asm", BOOT_DIR / "l2_s2" / "codegen_x64.asm"):
        source = path.read_text(encoding="utf-8")
        has_default_rel = "default rel" in source
        if has_default_rel != expected_default_rel:
            raise AssertionError(
                f"{path.relative_to(ROOT)}: expected default rel "
                f"{expected_default_rel}, got {has_default_rel}"
            )


def main() -> None:
    run_bootstrap()
    assert_dialect_output(expected_default_rel=False)

    run_bootstrap("--asm-dialect=nasm")
    assert_dialect_output(expected_default_rel=True)


if __name__ == "__main__":
    main()
