#!/usr/bin/env python3
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
BOOTSTRAP = ROOT / "tools" / "bootstrap.py"
BOOT_DIR = ROOT / "bootstrap"


def run_bootstrap(*args: str) -> str:
    result = subprocess.run(
        [sys.executable, str(BOOTSTRAP), *args],
        cwd=ROOT,
        capture_output=True,
        text=True,
        check=False,
    )
    output = result.stdout + result.stderr
    if result.returncode != 0:
        raise AssertionError(f"bootstrap failed with {result.returncode}:\n{output}")
    marker = "BOOTSTRAP FIXED-POINT OK"
    if marker not in output:
        raise AssertionError(f"missing {marker!r} in bootstrap output:\n{output}")
    return output


def main() -> None:
    run_bootstrap()
    run_bootstrap("--asm-dialect=nasm")


if __name__ == "__main__":
    main()
