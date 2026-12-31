#!/usr/bin/env python3
# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0
"""Matum 文档一致性门禁（ADR-0010）。

只校验结构，不判断语义。规则：
  1. frontmatter 完整、字段合法、状态合法、版本号格式正确
  2. doc_id 全局唯一（ADR 用 adr_id，且与文件名一致）
  3. ADR 编号从 0001 起连续、与 adr/README.md 索引一致
  4. Markdown 相对链接指向的文件存在
  5. docs/ 下每个 .md 都被 00-index.md 登记
  6. 文档中引用的 FR/NFR/ADR/T/RISK/BUG 编号都能找到定义
  7. 每条 FR/NFR 都在 07-traceability.md 中有对应行
  8. src/ir/ 中不得出现汇编方言文本与寄存器名（宪章 I-02）

用法：
  python tools/check_docs.py            # 校验当前仓库
  python tools/check_docs.py --selftest # 门禁自检（构造临时仓库，注入已知错误）
"""

from __future__ import annotations

import argparse
import re
import sys
import tempfile
from pathlib import Path

import env_config  # noqa: F401

REPO_ROOT = Path(__file__).resolve().parent.parent

CONTROLLED_STATUS = {"Draft", "Accepted", "Deprecated"}
ADR_STATUS = {"Proposed", "Accepted", "Superseded", "Deprecated", "Rejected"}
REQUIRED_KEYS = {
    "title",
    "version",
    "status",
    "owner",
    "last_reviewed",
    "source_of_truth",
}

# 索引文件（文档地图），必须登记 docs/ 下所有文档
INDEX_FILE = "docs/00-index.md"
REQ_FILE = "docs/03-requirements.md"
TRACE_FILE = "docs/07-traceability.md"
ADR_INDEX = "docs/adr/README.md"
ROADMAP_FILE = "docs/plan/roadmap.md"
RISKS_FILE = "docs/plan/risks.md"
BUGLOG_FILE = ".ai/bug-log.md"

# src/ir/ 禁止出现的方言与寄存器（I-02）。IR_ARG_XMM 是 ABI 类别，不在禁止列表内。
DIALECT_PATTERNS = [
    r"\bMASM\b",
    r"\bml64\b",
    r"\.intel_syntax\b",
    r"\bDWORD\s+PTR\b",
    r"\bdword\s+ptr\b",
    r"\.data\?",
    r"\bENDP\b",
    r"\b(?:r|e)(?:ax|bx|cx|dx|si|di|sp|bp)\b",
    r"\bxmm\d+\b",
    r"\bymm\d+\b",
]

LINK_RE = re.compile(r"!?\[[^\]]*\]\(([^)\s]+)(?:\s+\"[^\"]*\")?\)")
FENCE_RE = re.compile(r"^\s*(```|~~~)")
FR_RE = re.compile(r"\b(FR-\d{2})\b")
NFR_RE = re.compile(r"\b(NFR-\d{2})\b")
ADR_RE = re.compile(r"\b(ADR-\d{4})\b")
TASK_RE = re.compile(r"\b(T-\d{2})\b")
RISK_RE = re.compile(r"\b(RISK-\d{2})\b")
BUG_RE = re.compile(r"\b(BUG-\d{3})\b")
TABLE_ROW_RE = re.compile(r"^\s*\|\s*([A-Z]{2,5}-?\d{2,4})\s*\|", re.MULTILINE)


class Report:
    def __init__(self) -> None:
        self.errors: list[str] = []
        self.warnings: list[str] = []

    def error(self, msg: str) -> None:
        self.errors.append(msg)

    def warn(self, msg: str) -> None:
        self.warnings.append(msg)


def read_text(path: Path) -> str:
    return path.read_text(encoding="utf-8-sig")


def parse_frontmatter(text: str):
    """返回 (meta dict 或 None, 正文)。只支持 key: value 与本文件用到的标量。"""
    if not text.startswith("---"):
        return None, text
    lines = text.split("\n")
    if lines[0].strip() != "---":
        return None, text
    end = None
    for i in range(1, len(lines)):
        if lines[i].strip() == "---":
            end = i
            break
    if end is None:
        return None, text
    meta = {}
    for raw in lines[1:end]:
        line = raw.rstrip()
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        if ":" not in line:
            meta[line.strip()] = ""
            continue
        key, _, value = line.partition(":")
        meta[key.strip()] = value.strip()
    return meta, "\n".join(lines[end + 1 :])


def is_zh_mirror(root: Path, path: Path) -> bool:
    try:
        rel_parts = path.resolve().relative_to((root / "docs").resolve()).parts
        return bool(rel_parts) and rel_parts[0] == "zh-Hans"
    except ValueError:
        return False


def iter_markdown_files(root: Path):
    docs = sorted((root / "docs").rglob("*.md"))
    for path in docs:
        if "site" in path.parts or is_zh_mirror(root, path):
            continue
        yield path
    agents = root / "AGENTS.md"
    if agents.exists():
        yield agents


def iter_zh_mirror_files(root: Path):
    zh_dir = root / "docs" / "zh-Hans"
    if not zh_dir.is_dir():
        return
    for path in sorted(zh_dir.rglob("*.md")):
        if "site" in path.parts:
            continue
        yield path


def rel(root: Path, path: Path) -> str:
    try:
        return path.relative_to(root).as_posix()
    except ValueError:
        return str(path)


def check_frontmatter(root: Path, rep: Report):
    ids: dict[str, str] = {}
    for path in iter_markdown_files(root):
        text = read_text(path)
        meta, _body = parse_frontmatter(text)
        name = rel(root, path)
        if meta is None:
            rep.error(f"{name}: 缺少 frontmatter")
            continue
        missing = [k for k in REQUIRED_KEYS if k not in meta]
        is_adr = "adr_id" in meta or re.search(r"adr[/\\]\d{4}-", name)
        if is_adr and "adr_id" not in meta:
            missing.append("adr_id")
        if not is_adr and "doc_id" not in meta:
            missing.append("doc_id")
        if missing:
            rep.error(f"{name}: frontmatter 缺少字段 {', '.join(sorted(missing))}")

        version = meta.get("version", "")
        if version and not re.fullmatch(r"\d+\.\d+", version):
            rep.error(f"{name}: version 格式非法（{version}），应为 major.minor")

        status = meta.get("status", "")
        allowed = ADR_STATUS if is_adr else CONTROLLED_STATUS
        if status and status not in allowed:
            rep.error(f"{name}: status 非法（{status}），允许 {sorted(allowed)}")

        sot = meta.get("source_of_truth", "")
        if sot and sot not in {"true", "false"}:
            rep.error(f"{name}: source_of_truth 必须是 true/false（当前 {sot}）")

        reviewed = meta.get("last_reviewed", "")
        if reviewed and not re.fullmatch(r"\d{4}-\d{2}-\d{2}", reviewed):
            rep.error(f"{name}: last_reviewed 必须是 YYYY-MM-DD（当前 {reviewed}）")

        doc_id = meta.get("adr_id") or meta.get("doc_id")
        if doc_id:
            if name.endswith("adr/0000-template.md"):
                continue  # 模板占位 ID 跳过唯一性检查
            if doc_id in ids:
                rep.error(f"{name}: doc_id {doc_id} 与 {ids[doc_id]} 重复")
            else:
                ids[doc_id] = name

        if is_adr and not name.endswith("adr/README.md") and not name.endswith("0000-template.md"):
            m = re.search(r"adr[/\\](\d{4})-", name)
            if m and meta.get("adr_id") and meta["adr_id"] != f"ADR-{m.group(1)}":
                rep.error(f"{name}: adr_id {meta['adr_id']} 与文件名编号 {m.group(1)} 不一致")
    return ids


def check_adr_numbering(root: Path, rep: Report):
    adr_dir = root / "docs" / "adr"
    if not adr_dir.exists():
        rep.error("docs/adr/ 不存在")
        return
    numbers = []
    for path in sorted(adr_dir.glob("*.md")):
        m = re.match(r"(\d{4})-", path.name)
        if not m or path.name == "0000-template.md":
            continue
        numbers.append(int(m.group(1)))
    if not numbers:
        rep.error("docs/adr/ 下没有任何 ADR")
        return
    expected = list(range(1, max(numbers) + 1))
    missing = sorted(set(expected) - set(numbers))
    if missing:
        rep.error(f"ADR 编号不连续，缺少 {['%04d' % n for n in missing]}")

    index_path = root / ADR_INDEX
    if not index_path.exists():
        rep.error(f"{ADR_INDEX} 不存在")
        return
    text = read_text(index_path)
    listed = {int(n) for n in re.findall(r"\|\s*ADR-(\d{4})\s*\|", text)}
    only_files = set(numbers) - listed
    only_index = listed - set(numbers)
    if only_files:
        rep.error(f"ADR 索引缺少条目：{['ADR-%04d' % n for n in sorted(only_files)]}")
    if only_index:
        rep.error(f"ADR 索引中存在无文件的条目：{['ADR-%04d' % n for n in sorted(only_index)]}")


def strip_fences(text: str) -> str:
    out = []
    in_fence = False
    for line in text.split("\n"):
        if FENCE_RE.match(line):
            in_fence = not in_fence
            out.append("")
            continue
        out.append("" if in_fence else line)
    return "\n".join(out)


def strip_inline_code(text: str) -> str:
    """移除反引号包裹的行内代码跨度。

    行内代码中的 `[T](...)` 等示例不是 Markdown 链接，链接检查前应先剔除，
    避免把合法示例误报为失效链接。
    """
    out = []
    i = 0
    n = len(text)
    while i < n:
        if text[i] == "`":
            j = i
            while j < n and text[j] == "`":
                j += 1
            run = j - i
            k = j
            close = -1
            while k < n:
                if text[k] == "`":
                    m = k
                    while m < n and text[m] == "`":
                        m += 1
                    if m - k == run:
                        close = k
                        break
                    k = m
                else:
                    k += 1
            if close == -1:
                out.append(text[i:j])
                i = j
            else:
                out.append(" ")
                i = close + run
        else:
            out.append(text[i])
            i += 1
    return "".join(out)


def check_links(root: Path, rep: Report):
    for path in iter_markdown_files(root):
        text = strip_inline_code(strip_fences(read_text(path)))
        for target in LINK_RE.findall(text):
            if re.match(r"^[a-zA-Z][a-zA-Z0-9+.-]*:", target) or target.startswith("#"):
                continue
            clean = target.split("#", 1)[0]
            if not clean:
                continue
            resolved = (path.parent / clean).resolve()
            if not resolved.exists():
                rep.error(f"{rel(root, path)}: 链接目标不存在 -> {target}")


def check_index_coverage(root: Path, rep: Report):
    index_path = root / INDEX_FILE
    if not index_path.exists():
        rep.error(f"{INDEX_FILE} 不存在")
        return
    text = strip_inline_code(strip_fences(read_text(index_path)))
    linked = set()
    for target in LINK_RE.findall(text):
        if re.match(r"^[a-zA-Z][a-zA-Z0-9+.-]*:", target) or target.startswith("#"):
            continue
        clean = target.split("#", 1)[0]
        if not clean:
            continue
        linked.add((index_path.parent / clean).resolve())
    for path in (root / "docs").rglob("*.md"):
        if "site" in path.parts or is_zh_mirror(root, path):
            continue
        if path.resolve() == index_path.resolve():
            continue
        if path.resolve() not in linked:
            rep.error(f"{rel(root, path)}: 未在 {INDEX_FILE} 中登记")


def table_ids(path: Path, pattern: str) -> set[str]:
    if not path.exists():
        return set()
    text = read_text(path)
    return set(re.findall(pattern, text, re.MULTILINE))


def defined_fr(root: Path) -> set[str]:
    text = read_text(root / REQ_FILE) if (root / REQ_FILE).exists() else ""
    ids = set()
    for line in text.split("\n"):
        m = re.match(r"^\|\s*((?:NFR|FR)-\d{2})\s*\|", line)
        if m:
            ids.add(m.group(1))
    return ids


def check_id_references(root: Path, rep: Report):
    known_fr = defined_fr(root)
    known_adr = {
        "ADR-" + p.name[:4]
        for p in (root / "docs" / "adr").glob("*.md")
        if re.match(r"\d{4}-", p.name) and not p.name.startswith("0000")
    }
    known_t = table_ids(root / ROADMAP_FILE, r"^\|\s*(T-\d{2})\s*\|")
    known_risk = table_ids(root / RISKS_FILE, r"^\|\s*(RISK-\d{2})\s*\|")
    known_bug = table_ids(root / BUGLOG_FILE, r"^###\s+(BUG-\d{3})")

    for path in iter_markdown_files(root):
        name = rel(root, path)
        text = strip_fences(read_text(path))
        for fr in set(FR_RE.findall(text)) | set(NFR_RE.findall(text)):
            if fr not in known_fr:
                rep.error(f"{name}: 引用了未定义的需求 {fr}")
        for adr in set(ADR_RE.findall(text)):
            if adr not in known_adr:
                rep.error(f"{name}: 引用了不存在的 {adr}")
        for t in set(TASK_RE.findall(text)):
            if t not in known_t:
                rep.error(f"{name}: 引用了未在 roadmap 登记的任务 {t}")
        for r in set(RISK_RE.findall(text)):
            if r not in known_risk:
                rep.error(f"{name}: 引用了未登记的风险 {r}")
        for b in set(BUG_RE.findall(text)):
            if b not in known_bug:
                rep.error(f"{name}: 引用了未登记的缺陷 {b}")


def check_traceability(root: Path, rep: Report):
    trace = root / TRACE_FILE
    if not trace.exists():
        rep.error(f"{TRACE_FILE} 不存在")
        return
    text = read_text(trace)
    traced = set()
    for line in text.split("\n"):
        m = re.match(r"^\|\s*((?:NFR|FR)-\d{2})\s*\|", line)
        if m:
            traced.add(m.group(1))
    for fr in sorted(defined_fr(root) - traced):
        rep.error(f"{TRACE_FILE}: 缺少 {fr} 的追踪行")
    for fr in sorted(traced - defined_fr(root)):
        rep.error(f"{TRACE_FILE}: 存在未定义的追踪行 {fr}")


def check_ir_purity(root: Path, rep: Report):
    ir_dir = root / "src" / "ir"
    if not ir_dir.exists():
        return
    patterns = [re.compile(p) for p in DIALECT_PATTERNS]
    for path in sorted(ir_dir.rglob("*")):
        if path.suffix not in {".c", ".h"}:
            continue
        for lineno, line in enumerate(read_text(path).split("\n"), 1):
            for pat in patterns:
                if pat.search(line):
                    rep.error(
                        f"{rel(root, path)}:{lineno}: src/ir/ 出现方言/寄存器文本（I-02）：{line.strip()[:80]}"
                    )
                    break


def check_zh_mirrors(root: Path, rep: Report):
    """校验 docs/zh-Hans/ 中文译文镜像：
    - 不参与 doc_id 唯一性与 00-index 登记、不参与版本锁；
    - 若对应英文事实源 docs/<rel> 存在，则两者的 doc_id / adr_id 必须一致（编号以英文为准）；
    - 相对链接必须指向存在的文件。
    """
    zh_root = root / "docs" / "zh-Hans"
    if not zh_root.is_dir():
        return
    for path in iter_zh_mirror_files(root):
        name = rel(root, path)
        text = read_text(path)
        meta, _ = parse_frontmatter(text)
        if meta is None:
            rep.error(f"{name}: 中文镜像缺少 frontmatter")
        else:
            en_rel = path.relative_to(zh_root)
            en_path = root / "docs" / en_rel
            if en_path.is_file():
                en_meta, _ = parse_frontmatter(read_text(en_path))
                if en_meta is not None:
                    zh_id = meta.get("adr_id") or meta.get("doc_id")
                    en_id = en_meta.get("adr_id") or en_meta.get("doc_id")
                    if en_id and zh_id != en_id:
                        rep.error(
                            f"{name}: 编号 {zh_id!r} 与英文事实源 {rel(root, en_path)} ({en_id!r}) 不一致"
                        )
        for target in LINK_RE.findall(strip_inline_code(strip_fences(text))):
            if re.match(r"^[a-zA-Z][a-zA-Z0-9+.-]*:", target) or target.startswith("#"):
                continue
            clean = target.split("#", 1)[0]
            if not clean:
                continue
            resolved = (path.parent / clean).resolve()
            if not resolved.exists():
                rep.error(f"{name}: 链接目标不存在 -> {target}")


def run_checks(root: Path) -> Report:
    rep = Report()
    check_frontmatter(root, rep)
    check_adr_numbering(root, rep)
    check_links(root, rep)
    check_index_coverage(root, rep)
    check_zh_mirrors(root, rep)
    check_id_references(root, rep)
    check_traceability(root, rep)
    check_ir_purity(root, rep)
    return rep


def _write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")


def _fm(doc_id: str, extra: str = "") -> str:
    return (
        "---\n"
        f"title: {doc_id}\n"
        f"doc_id: {doc_id}\n"
        "version: 0.1\n"
        "status: Accepted\n"
        "owner: selftest\n"
        "last_reviewed: 2026-11-15\n"
        "source_of_truth: false\n"
        f"{extra}"
        "---\n\n"
    )


def _fm_adr(n: int) -> str:
    return (
        "---\n"
        f"title: ADR-{n:04d}\n"
        f"adr_id: ADR-{n:04d}\n"
        "version: 0.1\n"
        "status: Accepted\n"
        "owner: selftest\n"
        "last_reviewed: 2026-11-15\n"
        "source_of_truth: false\n"
        "---\n\n"
    )


def _build_valid_tree(root: Path) -> None:
    _write(root / "AGENTS.md", _fm("AGENTS") + "# AGENTS\n引用 ADR-0001 与 FR-01。\n")
    _write(
        root / "docs/00-index.md",
        _fm("INDEX")
        + "# 索引\n\n| 文件 |\n| --- |\n"
        + "| [宪章](./01-charter.md) |\n| [需求](./03-requirements.md) |\n"
        + "| [追踪](./07-traceability.md) |\n| [ADR 索引](./adr/README.md) |\n"
        + "| [ADR-0001](./adr/0001-x.md) |\n| [路线图](./plan/roadmap.md) |\n"
        + "| [风险](./plan/risks.md) |\n",
    )
    _write(root / "docs/01-charter.md", _fm("CHARTER") + "# 宪章\n不变量 I-01。\n")
    _write(
        root / "docs/03-requirements.md",
        _fm("REQ") + "# 需求\n\n| ID | 需求 |\n| --- | --- |\n| FR-01 | 词法 |\n",
    )
    _write(
        root / "docs/07-traceability.md",
        _fm("TRACE") + "# 追踪\n\n| FR | 测试 |\n| --- | --- |\n| FR-01 | basics |\n",
    )
    _write(root / "docs/plan/roadmap.md", _fm("ROADMAP") + "# 路线\n\n| ID | 任务 |\n| --- | --- |\n| T-01 | 框架 |\n")
    _write(root / "docs/plan/risks.md", _fm("RISKS") + "# 风险\n\n| ID | 风险 |\n| --- | --- |\n| RISK-01 | 漂移 |\n")
    _write(root / "docs/adr/README.md", _fm("ADR-INDEX") + "# ADR\n\n| 编号 | 标题 |\n| --- | --- |\n| ADR-0001 | 框架 |\n")
    _write(root / "docs/adr/0001-x.md", _fm_adr(1) + "# ADR-0001\n")
    _write(root / ".ai/bug-log.md", "# Bug 台账\n\n### BUG-001 示例\n")
    _write(root / "src/ir/ir.c", "/* 平台无关 */\nint x = 1;\n")


def selftest() -> int:
    """构造最小合法仓库，再逐条注入已知错误，确认门禁确实报错。"""
    failures: list[str] = []

    def expect(name: str, mutate, needle: str) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            _build_valid_tree(root)
            rep = run_checks(root)
            if rep.errors:
                failures.append(f"[{name}] 基线不应报错，实际：{rep.errors[0]}")
                return
            mutate(root)
            rep = run_checks(root)
            if not any(needle in e for e in rep.errors):
                failures.append(f"[{name}] 未捕获预期错误（期望含「{needle}」），实际：{rep.errors}")

    def add_doc_missing_key(root: Path) -> None:
        _write(
            root / "docs/02-glossary.md",
            "---\ntitle: 术语\ndoc_id: GLOSSARY\nstatus: Accepted\n---\n\n# 术语\n",
        )

    def dup_doc_id(root: Path) -> None:
        _write(root / "docs/02-glossary.md", _fm("CHARTER") + "# 重复 ID\n")

    def broken_link(root: Path) -> None:
        _write(
            root / "docs/02-glossary.md",
            _fm("GLOSSARY") + "# 术语\n见 [不存在](./09-nope.md)。\n",
        )

    def adr_gap(root: Path) -> None:
        _write(root / "docs/adr/0003-y.md", _fm_adr(3) + "# ADR-0003\n")

    def index_missing(root: Path) -> None:
        _write(root / "docs/02-glossary.md", _fm("GLOSSARY") + "# 术语\n")

    def dangling_fr(root: Path) -> None:
        _write(root / "docs/02-glossary.md", _fm("GLOSSARY") + "# 术语\n见 FR-99。\n")

    def missing_trace(root: Path) -> None:
        _write(
            root / "docs/03-requirements.md",
            _fm("REQ") + "# 需求\n\n| ID | 需求 |\n| --- | --- |\n| FR-01 | 词法 |\n| FR-02 | 语法 |\n",
        )

    def ir_leak(root: Path) -> None:
        _write(root / "src/ir/x64_emit.c", 'const char *s = "    DWORD PTR [rbp-8]\\n";\n')

    def bad_status(root: Path) -> None:
        _write(
            root / "docs/02-glossary.md",
            _fm("GLOSSARY").replace("status: Accepted", "status: Done") + "# 术语\n",
        )

    expect("缺少 frontmatter 字段", add_doc_missing_key, "缺少字段")
    expect("doc_id 重复", dup_doc_id, "重复")
    expect("链接失效", broken_link, "链接目标不存在")
    expect("ADR 断号", adr_gap, "不连续")
    expect("索引漏登记", index_missing, "未在")
    expect("悬空 FR 引用", dangling_fr, "未定义的需求")
    expect("追踪矩阵漏行", missing_trace, "缺少 FR-02 的追踪行")
    expect("IR 方言泄漏", ir_leak, "I-02")
    expect("非法 status", bad_status, "status 非法")

    # 行内代码中的 [x](y) 不是 Markdown 链接，不应误报
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        _build_valid_tree(root)
        _write(
            root / "docs/01-charter.md",
            _fm("CHARTER") + "# 宪章\n不变量 I-01。示例 `fn f[T](...)` 与 `[x](not-a-link)`。\n",
        )
        rep = run_checks(root)
        if rep.errors:
            failures.append(f"[行内代码链接误报] 不应报错，实际：{rep.errors}")

    if failures:
        print("SELFTEST FAILED")
        for f in failures:
            print("  - " + f)
        return 1
    print("SELFTEST OK: 9/9 rules caught injected errors, inline code links clean, minimal repo 0 error")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Matum 文档一致性门禁")
    parser.add_argument("--selftest", action="store_true", help="自检：注入已知错误验证规则")
    parser.add_argument("--root", default=str(REPO_ROOT), help="仓库根目录（默认本仓库）")
    args = parser.parse_args()

    if args.selftest:
        return selftest()

    root = Path(args.root).resolve()
    rep = run_checks(root)

    for w in rep.warnings:
        print(f"WARN  {w}")
    for e in rep.errors:
        print(f"ERROR {e}")
    print()
    print(f"check_docs: {len(rep.errors)} error / {len(rep.warnings)} warning")
    return 1 if rep.errors else 0


if __name__ == "__main__":
    sys.exit(main())
