#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""Matum 提示音（docs/process/notification-protocol.md）。

  done      上行二音 880 → 1174 Hz   任务完成
  attention 下行三音 660 → 523 → 440 Hz  停下等待交互
  fail      低沉二音 330 → 220 Hz    门禁/校验失败

用法：
  python tools/notify.py --type done
  python tools/notify.py --type attention --dry-run
  python tools/notify.py --type fail --strict    # 播放失败返回非零

播放失败一律降级为终端 BEL，退出码 0（除非 --strict）。这是协作信号，不是验收依据。
"""

from __future__ import annotations

import argparse
import math
import os
import platform
import shutil
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

import env_config  # noqa: F401

SAMPLE_RATE = 44100
NOTE_SECONDS = 0.16
GAP_SECONDS = 0.04
VOLUME = 0.35
FADE_SECONDS = 0.012

PATTERNS = {
    "done": [880.0, 1174.0],
    "attention": [660.0, 523.25, 440.0],
    "fail": [330.0, 220.0],
}


def tone(freq: float, seconds: float) -> list[int]:
    total = int(SAMPLE_RATE * seconds)
    fade = max(1, int(SAMPLE_RATE * FADE_SECONDS))
    samples = []
    for i in range(total):
        envelope = 1.0
        if i < fade:
            envelope = i / fade
        elif i > total - fade:
            envelope = max(0.0, (total - i) / fade)
        value = VOLUME * envelope * math.sin(2 * math.pi * freq * i / SAMPLE_RATE)
        samples.append(int(value * 32767))
    return samples


def synth(kind: str) -> list[int]:
    gap = [0] * int(SAMPLE_RATE * GAP_SECONDS)
    out: list[int] = []
    for index, freq in enumerate(PATTERNS[kind]):
        if index:
            out.extend(gap)
        out.extend(tone(freq, NOTE_SECONDS))
    return out


def write_wav(samples: list[int], path: Path) -> None:
    with wave.open(str(path), "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(SAMPLE_RATE)
        wav.writeframes(b"".join(struct.pack("<h", s) for s in samples))


def play(path: Path) -> tuple[bool, str]:
    system = platform.system()
    try:
        if system == "Windows":
            ps = shutil.which("powershell") or shutil.which("pwsh")
            if not ps:
                return False, "找不到 powershell"
            cmd = [
                ps,
                "-NoProfile",
                "-NonInteractive",
                "-Command",
                f"(New-Object Media.SoundPlayer '{path}').PlaySync()",
            ]
            proc = subprocess.run(cmd, capture_output=True, timeout=15)
            return proc.returncode == 0, f"powershell rc={proc.returncode}"
        if system == "Darwin":
            if not shutil.which("afplay"):
                return False, "找不到 afplay"
            proc = subprocess.run(["afplay", str(path)], capture_output=True, timeout=15)
            return proc.returncode == 0, f"afplay rc={proc.returncode}"
        if shutil.which("aplay"):
            proc = subprocess.run(["aplay", "-q", str(path)], capture_output=True, timeout=15)
            return proc.returncode == 0, f"aplay rc={proc.returncode}"
        if shutil.which("paplay"):
            proc = subprocess.run(["paplay", str(path)], capture_output=True, timeout=15)
            return proc.returncode == 0, f"paplay rc={proc.returncode}"
        return False, "无可用播放器（aplay/paplay）"
    except Exception as exc:  # 播放失败不得影响任务
        return False, f"{type(exc).__name__}: {exc}"


def main() -> int:
    parser = argparse.ArgumentParser(description="Matum 提示音")
    parser.add_argument("--type", required=True, choices=sorted(PATTERNS), help="提示音类型")
    parser.add_argument("--dry-run", action="store_true", help="只合成不播放（CI/无人值守）")
    parser.add_argument("--strict", action="store_true", help="播放失败返回非零")
    args = parser.parse_args()

    samples = synth(args.type)
    if args.dry_run:
        print(f"[dry-run] {args.type}: {len(samples)} samples / {len(samples) / SAMPLE_RATE:.2f}s")
        return 0

    fd, name = tempfile.mkstemp(prefix="matum-cue-", suffix=".wav")
    os.close(fd)
    path = Path(name)
    try:
        write_wav(samples, path)
        ok, detail = play(path)
    finally:
        try:
            path.unlink()
        except OSError:
            pass

    if ok:
        print(f"notify: {args.type} played ({detail})")
        return 0

    sys.stdout.write("\a")
    sys.stdout.flush()
    print(f"notify: {args.type} failed ({detail}), fell back to terminal BEL")
    return 1 if args.strict else 0


if __name__ == "__main__":
    sys.exit(main())
