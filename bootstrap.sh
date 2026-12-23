#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
cd "$ROOT"

if ! command -v tatum >/dev/null 2>&1 && [ -x "$ROOT/../tatum/build-release/bin/tatum" ]; then
    export PATH="$ROOT/../tatum/build-release/bin:$PATH"
fi

MODE="all"
ASM_DIALECT="tatum"
while [ $# -gt 0 ]; do
    case "$1" in
        --mode) MODE="$2"; shift 2 ;;
        --mode=*) MODE="${1#*=}"; shift ;;
        --asm-dialect) ASM_DIALECT="$2"; shift 2 ;;
        --asm-dialect=*) ASM_DIALECT="${1#*=}"; shift ;;
        *) echo "usage: $0 [--mode l1|l2|all] [--asm-dialect tatum|nasm]" >&2; exit 2 ;;
    esac
done

if [ "$ASM_DIALECT" != "tatum" ] && [ "$ASM_DIALECT" != "nasm" ]; then
    echo "error: --asm-dialect must be tatum or nasm" >&2
    exit 2
fi

BUILD_DIR="$ROOT/build"
BOOT_DIR="$ROOT/bootstrap"
mkdir -p "$BOOT_DIR"

echo "=== [stage0] build/matumc via CMake ==="
if [ ! -x "$BUILD_DIR/matumc" ]; then
    cmake -S "$ROOT" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Debug
fi
cmake --build "$BUILD_DIR" -j

if [ "$MODE" = "l1" ] || [ "$MODE" = "all" ]; then
    echo "=== [L1 stage1] matumc -> bootstrap/stage1 ==="
    "$BUILD_DIR/matumc" -o "$BOOT_DIR/stage1" "$ROOT/matumc_linux.mtm"

    echo "=== [L1 stage1] bootstrap/stage1 matumc_linux.mtm -> bootstrap/stage1.asm ==="
    rm -f "$ROOT/matumc_linux.asm"
    "$BOOT_DIR/stage1" "$ROOT/matumc_linux.mtm" "--asm-dialect=$ASM_DIALECT"
    mv "$ROOT/matumc_linux.asm" "$BOOT_DIR/stage1.asm"

    echo "=== [L1 stage2] tatum ($ASM_DIALECT) + tatum-link -> bootstrap/stage2 ==="
    tatum --syntax="$ASM_DIALECT" -f elf64 -o "$BOOT_DIR/stage2.o" "$BOOT_DIR/stage1.asm"
    tatum-link -e _start -o "$BOOT_DIR/stage2" "$BOOT_DIR/stage2.o"

    echo "=== [L1 stage2] bootstrap/stage2 matumc_linux.mtm -> bootstrap/stage2.asm ==="
    "$BOOT_DIR/stage2" "$ROOT/matumc_linux.mtm" "--asm-dialect=$ASM_DIALECT"
    mv "$ROOT/matumc_linux.asm" "$BOOT_DIR/stage2.asm"

    H1=$(sha256sum "$BOOT_DIR/stage1.asm" | awk "{print \$1}")
    H2=$(sha256sum "$BOOT_DIR/stage2.asm" | awk "{print \$1}")
    echo "L1 stage1.asm SHA256: $H1"
    echo "L1 stage2.asm SHA256: $H2"
    [ "$H1" = "$H2" ] || { echo "FAIL: L1 fixed-point mismatch!" >&2; exit 1; }
    echo "L1 BOOTSTRAP FIXED-POINT OK"
fi

if [ "$MODE" = "l2" ] || [ "$MODE" = "all" ]; then
    echo "=== [L2 stage1] matumc --manifest compiler/matum.toml -> bootstrap/l2_stage1 ==="
    "$BUILD_DIR/matumc" --manifest "$ROOT/compiler/matum.toml" -o "$BOOT_DIR/l2_stage1"

    rm -rf "$BOOT_DIR/l2_s2" "$BOOT_DIR/l2_s3"
    mkdir -p "$BOOT_DIR/l2_s2" "$BOOT_DIR/l2_s3"

    echo "=== [L2 stage2] l2_stage1 --target=linux-x64 --asm-dialect=$ASM_DIALECT -> l2_stage2 ==="
    "$BOOT_DIR/l2_stage1" --target=linux-x64 "--asm-dialect=$ASM_DIALECT" --manifest "$ROOT/compiler/matum.toml" -o "$BOOT_DIR/l2_s2/l2_stage2"

    echo "=== [L2 stage3] l2_stage2 --target=linux-x64 --asm-dialect=$ASM_DIALECT -> l2_stage3 ==="
    "$BOOT_DIR/l2_s2/l2_stage2" --target=linux-x64 "--asm-dialect=$ASM_DIALECT" --manifest "$ROOT/compiler/matum.toml" -o "$BOOT_DIR/l2_s3/l2_stage3"

    for m in diag tokens lexer ast parser codegen_x64 pkg_meta pkg_verify pkg_fetch backend_8086 driver; do
        M2=$(sha256sum "$BOOT_DIR/l2_s2/$m.asm" | awk "{print \$1}")
        M3=$(sha256sum "$BOOT_DIR/l2_s3/$m.asm" | awk "{print \$1}")
        if [ "$M2" != "$M3" ]; then
            echo "FAIL: L2 module $m.asm mismatch ($M2 != $M3)" >&2
            exit 1
        fi
    done

    B2=$(sha256sum "$BOOT_DIR/l2_s2/l2_stage2" | awk "{print \$1}")
    B3=$(sha256sum "$BOOT_DIR/l2_s3/l2_stage3" | awk "{print \$1}")
    echo "L2 l2_stage2 ELF64 SHA256: $B2"
    echo "L2 l2_stage3 ELF64 SHA256: $B3"
    [ "$B2" = "$B3" ] || { echo "FAIL: L2 binary fixed-point mismatch!" >&2; exit 1; }
    echo "L2 BOOTSTRAP FIXED-POINT OK (11 modules + static ELF64 binary bit-identical)"
fi
