#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
cd "$ROOT"

BUILD_DIR="$ROOT/build"
BOOT_DIR="$ROOT/bootstrap"
mkdir -p "$BOOT_DIR"

echo "=== [stage0] build/matumc via CMake ==="
if [ ! -x "$BUILD_DIR/matumc" ]; then
    cmake -S "$ROOT" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Debug
fi
cmake --build "$BUILD_DIR" -j

echo "=== [stage1] matumc -> bootstrap/stage1 ==="
"$BUILD_DIR/matumc" -o "$BOOT_DIR/stage1" "$ROOT/matumc_linux.mtm"

echo "=== [stage1] bootstrap/stage1 matumc_linux.mtm -> bootstrap/stage1.asm ==="
rm -f "$ROOT/matumc_linux.asm"
"$BOOT_DIR/stage1" "$ROOT/matumc_linux.mtm"
mv "$ROOT/matumc_linux.asm" "$BOOT_DIR/stage1.asm"

echo "=== [stage2] tatum + tatum-link -> bootstrap/stage2 ==="
tatum --syntax=nasm -f elf64 -o "$BOOT_DIR/stage2.o" "$BOOT_DIR/stage1.asm"
tatum-link -e _start -o "$BOOT_DIR/stage2" "$BOOT_DIR/stage2.o"

echo "=== [stage2] bootstrap/stage2 matumc_linux.mtm -> bootstrap/stage2.asm ==="
"$BOOT_DIR/stage2" "$ROOT/matumc_linux.mtm"
mv "$ROOT/matumc_linux.asm" "$BOOT_DIR/stage2.asm"

H1=$(sha256sum "$BOOT_DIR/stage1.asm" | awk "{print \$1}")
H2=$(sha256sum "$BOOT_DIR/stage2.asm" | awk "{print \$1}")
echo "stage1.asm SHA256: $H1"
echo "stage2.asm SHA256: $H2"
if [ "$H1" != "$H2" ]; then
    echo "FAIL: fixed-point mismatch!" >&2
    exit 1
fi
echo "BOOTSTRAP FIXED-POINT OK (tatum + tatum-link, static ELF64)"
