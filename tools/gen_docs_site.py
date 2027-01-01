#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""把 docs/**/*.md（以及 AGENTS.md、README.md）渲染成静态 HTML 站点（ADR-0011）。

Markdown 是唯一权威；本脚本只负责本地阅读，产物写入 docs/site/（不入库）。
只支持本项目实际使用的语法子集：标题、段落、列表、表格、围栏代码、引用块、分隔线，
行内代码 / 粗体 / 斜体 / 链接。遇到不认识的写法按字面输出，不静默吞内容。

用法：
  python tools/gen_docs_site.py           # 生成 docs/site/
  python tools/gen_docs_site.py --check   # 校验产物是否与源一致（未生成则报错）
"""

from __future__ import annotations

import argparse
import html
import posixpath
import re
import shutil
import sys
from pathlib import Path

import env_config  # noqa: F401

REPO_ROOT = Path(__file__).resolve().parent.parent
OUT_DIR = REPO_ROOT / "docs" / "site"

CSS = """
:root { color-scheme: light dark; }
* { box-sizing: border-box; }
body { margin: 0 auto; max-width: 980px; padding: 2rem 1.25rem 4rem;
  font: 15px/1.75 -apple-system, "Segoe UI", "Microsoft YaHei", sans-serif;
  color: #1f2328; background: #fff; }
nav.crumb { font-size: 13px; margin-bottom: 1.5rem; color: #57606a; }
nav.crumb a { color: #0969da; text-decoration: none; }
h1, h2, h3, h4 { line-height: 1.3; margin: 1.8em 0 .6em; }
h1 { font-size: 1.9rem; border-bottom: 1px solid #d0d7de; padding-bottom: .3rem; }
h2 { font-size: 1.35rem; border-bottom: 1px solid #eaeef2; padding-bottom: .25rem; }
h3 { font-size: 1.1rem; }
a { color: #0969da; }
code { background: #f6f8fa; padding: .15em .35em; border-radius: 4px;
  font: 90%/1.5 Consolas, "Cascadia Mono", monospace; }
pre { background: #f6f8fa; padding: .9rem 1rem; border-radius: 6px; overflow-x: auto; }
pre code { background: none; padding: 0; }
table { border-collapse: collapse; width: 100%; margin: 1rem 0; font-size: 14px; }
th, td { border: 1px solid #d0d7de; padding: .4rem .6rem; text-align: left; vertical-align: top; }
th { background: #f6f8fa; }
blockquote { margin: 1rem 0; padding: .2rem 1rem; border-left: 3px solid #d0d7de; color: #57606a; }
.deprecated { background: #fff8c5; border: 1px solid #d4a72c; padding: .6rem .9rem;
  border-radius: 6px; margin: 0 0 1.4rem; }
footer { margin-top: 3rem; padding-top: 1rem; border-top: 1px solid #eaeef2;
  color: #57606a; font-size: 12px; }
ul.toc { list-style: none; padding-left: 0; }
ul.toc > li { margin: .35rem 0; }
@media (prefers-color-scheme: dark) {
  body { background: #0d1117; color: #c9d1d9; }
  h1, h2 { border-color: #30363d; }
  code, pre, th { background: #161b22; }
  th, td { border-color: #30363d; }
  a, nav.crumb a { color: #58a6ff; }
  blockquote { border-color: #30363d; color: #8b949e; }
  footer { border-color: #30363d; }
}
"""

FENCE_RE = re.compile(r"^\s*(```+|~~~+)\s*([\w+-]*)\s*$")
HEADING_RE = re.compile(r"^(#{1,6})\s+(.*)$")
TABLE_SEP_RE = re.compile(r"^\s*\|?[\s:|-]+\|[\s:|-]*$")
UL_RE = re.compile(r"^(\s*)[-*+]\s+(.*)$")
OL_RE = re.compile(r"^(\s*)(\d+)[.)]\s+(.*)$")
HR_RE = re.compile(r"^\s*(-{3,}|\*{3,}|_{3,})\s*$")


def strip_frontmatter(text: str) -> tuple[dict[str, str], str]:
    if not text.startswith("---"):
        return {}, text
    lines = text.split("\n")
    for i in range(1, len(lines)):
        if lines[i].strip() == "---":
            meta = {}
            for raw in lines[1:i]:
                if ":" in raw:
                    k, _, v = raw.partition(":")
                    meta[k.strip()] = v.strip()
            return meta, "\n".join(lines[i + 1 :])
    return {}, text


def inline(text: str) -> str:
    """行内渲染：先整体转义，再按 token 还原结构。"""
    tokens: list[str] = []

    def stash(fragment: str) -> str:
        tokens.append(fragment)
        return f"\x00{len(tokens) - 1}\x00"

    def code_sub(m: re.Match[str]) -> str:
        return stash(f"<code>{html.escape(m.group(1))}</code>")

    text = re.sub(r"`([^`]+)`", code_sub, text)

    def link_sub(m: re.Match[str]) -> str:
        label = html.escape(m.group(1))
        href = m.group(2)
        if href.endswith(".md") and not re.match(r"^[a-z]+:", href):
            href = href[:-3] + ".html"
        return stash(f'<a href="{html.escape(href, quote=True)}">{label}</a>')

    text = re.sub(r"\[([^\]]+)\]\(([^)\s]+)\)", link_sub, text)
    text = html.escape(text)

    text = re.sub(r"\*\*([^*]+)\*\*", r"<strong>\1</strong>", text)
    text = re.sub(r"(?<![\w*])\*([^*\n]+)\*(?![\w*])", r"<em>\1</em>", text)

    for idx, frag in enumerate(tokens):
        text = text.replace(f"\x00{idx}\x00", frag)
    return text


def split_row(line: str) -> list[str]:
    line = line.strip()
    if line.startswith("|"):
        line = line[1:]
    if line.endswith("|"):
        line = line[:-1]
    return [cell.strip() for cell in line.split("|")]


def render(md: str) -> tuple[dict[str, str], str]:
    meta, body = strip_frontmatter(md)
    lines = body.split("\n")
    out: list[str] = []
    i = 0
    n = len(lines)

    while i < n:
        line = lines[i]
        if not line.strip():
            i += 1
            continue

        fence = FENCE_RE.match(line)
        if fence:
            marker = fence.group(1)[0] * 3
            lang = fence.group(2)
            i += 1
            buf = []
            while i < n and not lines[i].strip().startswith(marker):
                buf.append(lines[i])
                i += 1
            i += 1
            cls = f' class="language-{lang}"' if lang else ""
            out.append(f"<pre><code{cls}>{html.escape(chr(10).join(buf))}</code></pre>")
            continue

        heading = HEADING_RE.match(line)
        if heading:
            level = len(heading.group(1))
            out.append(f"<h{level}>{inline(heading.group(2).strip())}</h{level}>")
            i += 1
            continue

        if HR_RE.match(line):
            out.append("<hr>")
            i += 1
            continue

        if line.lstrip().startswith("|") and i + 1 < n and TABLE_SEP_RE.match(lines[i + 1]):
            header = split_row(line)
            i += 2
            rows = []
            while i < n and lines[i].lstrip().startswith("|"):
                rows.append(split_row(lines[i]))
                i += 1
            out.append("<table>")
            out.append("<thead><tr>" + "".join(f"<th>{inline(c)}</th>" for c in header) + "</tr></thead>")
            out.append("<tbody>")
            for row in rows:
                cells = row + [""] * (len(header) - len(row))
                out.append("<tr>" + "".join(f"<td>{inline(c)}</td>" for c in cells) + "</tr>")
            out.append("</tbody></table>")
            continue

        if line.lstrip().startswith(">"):
            buf = []
            while i < n and lines[i].lstrip().startswith(">"):
                buf.append(lines[i].lstrip()[1:].strip())
                i += 1
            out.append("<blockquote>" + "<br>".join(inline(x) for x in buf) + "</blockquote>")
            continue

        if UL_RE.match(line):
            items = []
            while i < n and UL_RE.match(lines[i]):
                items.append(UL_RE.match(lines[i]).group(2))  # type: ignore[union-attr]
                i += 1
            out.append("<ul>" + "".join(f"<li>{inline(x)}</li>" for x in items) + "</ul>")
            continue

        if OL_RE.match(line):
            items = []
            while i < n and OL_RE.match(lines[i]):
                items.append(OL_RE.match(lines[i]).group(3))  # type: ignore[union-attr]
                i += 1
            out.append("<ol>" + "".join(f"<li>{inline(x)}</li>" for x in items) + "</ol>")
            continue

        buf = []
        while i < n and lines[i].strip() and not (
            FENCE_RE.match(lines[i])
            or HEADING_RE.match(lines[i])
            or HR_RE.match(lines[i])
            or UL_RE.match(lines[i])
            or OL_RE.match(lines[i])
            or lines[i].lstrip().startswith(">")
            or lines[i].lstrip().startswith("|")
        ):
            buf.append(lines[i].strip())
            i += 1
        if not buf:
            # BUG-097: 孤立 `|` 行（表格分支不成立）按普通段落文本消费，
            # 保证 i 必前进，避免空 <p></p> 无限追加导致门禁挂死。
            buf.append(lines[i].strip())
            i += 1
        out.append("<p>" + inline(" ".join(buf)) + "</p>")

    return meta, "\n".join(out)


def selftest() -> int:
    """纯内存自检：畸形孤立管道行不得死循环，正常表格渲染逐字节不变。"""
    _, orphan = render("| orphan\n")
    if orphan != "<p>| orphan</p>":
        print(f"selftest: 孤立管道行渲染异常: {orphan!r}")
        return 1
    _, mixed = render("| orphan\n\n| a | b |\n| --- | --- |\n| 1 | 2 |\n")
    if "<p>| orphan</p>" not in mixed or "<td>1</td>" not in mixed or "<td>2</td>" not in mixed:
        print(f"selftest: 孤立管道行 + 表格渲染异常: {mixed!r}")
        return 1
    print("gen_docs_site selftest: OK")
    return 0


def fix_links(body: str, doc_rel: str) -> str:
    """把相对链接按站点布局（docs/ 前缀被剥掉）重新定位。"""
    doc_dir = posixpath.dirname(doc_rel)

    def repl(m: re.Match[str]) -> str:
        href = m.group(1)
        if re.match(r"^[a-zA-Z][a-zA-Z0-9+.-]*:", href) or href.startswith("#"):
            return m.group(0)
        path, sep, frag = href.partition("#")
        if not path:
            return m.group(0)
        resolved = posixpath.normpath(posixpath.join(doc_dir, path))
        if resolved.startswith("docs/"):
            resolved = resolved[len("docs/") :]
        elif resolved.startswith("../"):
            resolved = posixpath.basename(path)
        return f'href="{html.escape(resolved + sep + frag, quote=True)}"'

    return re.sub(r'href="([^"]+)"', repl, body)


def page(title: str, rel: str, body: str, meta: dict[str, str]) -> str:
    depth = rel.count("/")
    back = "../" * depth if depth else ""
    status = meta.get("status", "")
    banner = ""
    if status == "Deprecated":
        banner = '<div class="deprecated">本文档已标记为 <strong>Deprecated</strong>，内容可能过时，请以索引指向的替代文档为准。</div>'
    version = meta.get("version", "")
    foot = f"<footer>{html.escape(title)} · doc_id {html.escape(meta.get('doc_id') or meta.get('adr_id') or '—')} · v{html.escape(version)} · {html.escape(status)}</footer>"
    return f"""<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{html.escape(title)}</title>
<style>{CSS}</style>
</head>
<body>
<nav class="crumb"><a href="{back}site-map.html">← 全部文档</a> · <a href="{back}index.html">文档索引</a></nav>
{banner}
{body}
{foot}
</body>
</html>
"""


def collect_sources() -> list[Path]:
    sources: list[Path] = []
    for path in sorted((REPO_ROOT / "docs").rglob("*.md")):
        if "site" in path.parts:
            continue
        sources.append(path)
    for name in ("AGENTS.md", "README.md", "CONTRIBUTING.md", "CHANGELOG.md"):
        p = REPO_ROOT / name
        if p.exists():
            sources.append(p)
    return sources


def build_index(rendered: list[tuple[str, str, dict[str, str]]]) -> str:
    groups: dict[str, list[tuple[str, str, str]]] = {}
    for rel, title, meta in rendered:
        parent = str(Path(rel).parent.as_posix())
        groups.setdefault(parent, []).append((rel, title, meta.get("status", "")))
    parts = ["<h1>Matum 文档站点</h1>",
             "<p>本页由 <code>tools/gen_docs_site.py</code> 从 Markdown 生成，"
             "产物位于 <code>docs/site/</code>，不入库。权威内容始终是同名 <code>.md</code>。</p>"]
    for parent in sorted(groups):
        label = "仓库根" if parent == "." else parent
        parts.append(f"<h2>{html.escape(label)}</h2><ul class=\"toc\">")
        for rel, title, status in sorted(groups[parent]):
            target = rel[:-3] + ".html" if rel.endswith(".md") else rel + ".html"
            target = target.replace("docs/", "")
            badge = " <em>(Deprecated)</em>" if status == "Deprecated" else ""
            parts.append(f'<li><a href="{html.escape(target)}">{html.escape(title)}</a>{badge}</li>')
        parts.append("</ul>")
    return page("Matum 文档站点", "", "\n".join(parts), {"doc_id": "SITE", "version": "—", "status": "Generated"})


def render_pages() -> dict[str, str]:
    """把所有文档渲染成 {产物相对路径: HTML 文本}，最后一项是 index.html。

    纯内存，不落盘：`--check` 只要重新渲染一遍再和产物比对，不需要临时目录。
    这一条是被环境逼出来的——宿主按回合限制删除次数（RISK-13/14），额度用尽时
    进程会被直接掐掉（不是抛异常，`try/except` 兜不住），于是"清理临时目录"变成了
    门禁假红的来源。少写一次磁盘，就少一个能假红的地方。"""
    pages: dict[str, str] = {}
    rendered: list[tuple[str, str, dict[str, str]]] = []
    for src in collect_sources():
        rel = src.relative_to(REPO_ROOT).as_posix()
        meta, body = render(src.read_text(encoding="utf-8-sig"))
        title = meta.get("title") or Path(rel).stem
        rendered.append((rel, title, meta))
        out_rel = rel[:-3] + ".html"
        if out_rel.startswith("docs/"):
            out_rel = out_rel[len("docs/") :]
        pages[out_rel] = page(title, out_rel, fix_links(body, rel), meta)
    index_html = build_index(rendered)
    if "index.html" in pages:
        pages["site-map.html"] = index_html
    else:
        pages["index.html"] = index_html
    return pages


def generate(out_dir: Path) -> tuple[int, list[str]]:
    pages = render_pages()
    for out_rel, text in pages.items():
        dest = out_dir / out_rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_text(text, encoding="utf-8", newline="\n")
    return len(pages) - 1, []


def main() -> int:
    parser = argparse.ArgumentParser(description="生成 Matum 文档站点（Markdown → HTML）")
    parser.add_argument("--check", action="store_true", help="校验已有产物是否与源一致")
    parser.add_argument("--selftest", action="store_true", help="自检：孤立管道行不死循环且表格渲染不变")
    args = parser.parse_args()

    if args.selftest:
        return selftest()

    if args.check:
        if not OUT_DIR.exists():
            print(f"ERROR {OUT_DIR} does not exist; run python tools/gen_docs_site.py first")
            return 1
        # 纯内存比对：没有临时目录，也就没有「清理被环境拦下」这条假红路径
        # （RISK-13/14：宿主的删除配额用尽时会直接掐掉进程）。
        diff: list[str] = []
        for out_rel, text in sorted(render_pages().items()):
            target = OUT_DIR / out_rel
            if not target.exists():
                diff.append(f"missing {out_rel}")
            elif target.read_text(encoding="utf-8") != text:
                diff.append(f"stale {out_rel}")
        for d in diff:
            print(f"ERROR {d}")
        print()
        print(f"docs_site: {len(diff)} error")
        return 1 if diff else 0

    if OUT_DIR.exists():
        shutil.rmtree(OUT_DIR)
    count, _ = generate(OUT_DIR)
    print(f"generated {count + 1} pages -> {OUT_DIR.relative_to(REPO_ROOT).as_posix()}/index.html")
    return 0


if __name__ == "__main__":
    sys.exit(main())
