#!/usr/bin/env python3
"""Insert a blank line between consecutive sibling if blocks."""

from __future__ import print_function

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

SKIP_DIR_NAMES = {"thirdparty", "node_modules", ".git", "build", "build-ut"}
SKIP_FILES = {"fakeit.hpp"}

CLOSE_BRACE = re.compile(r"^\s*\}\s*$")
IF_START = re.compile(r"^(\s*)if\s*\(")
ELSE = re.compile(r"^\s*else\b")


def should_skip(path):
    s = str(path)
    if path.name in SKIP_FILES:
        return True
    for part in path.parts:
        if part in SKIP_DIR_NAMES:
            return True
        if part.startswith("sipui_"):
            return True
        if re.match(r"^v\d", part) or re.match(r"^x1v\d", part) or re.match(r"^l2v\d", part):
            return True
    if "/adapters/" in s and "/include/" in s:
        return True
    return False


def line_indent(line):
    return len(line) - len(line.lstrip(" \t"))


def next_nonempty(lines, start):
    j = start
    while j < len(lines) and not lines[j].strip():
        j += 1
    return j


def has_blank_between(lines, a, b):
    for k in range(a + 1, b):
        if not lines[k].strip():
            return True
    return False


def sibling_if_after(lines, idx):
    """Return index of a sibling if immediately after idx, or -1."""
    if idx + 1 >= len(lines):
        return -1
    if has_blank_between(lines, idx, idx + 1):
        j = next_nonempty(lines, idx + 1)
    else:
        j = idx + 1
        if j >= len(lines):
            return -1
    if ELSE.match(lines[j]):
        return -1
    match = IF_START.match(lines[j])
    if not match:
        return -1
    return j


def format_text(text):
    lines = text.splitlines(True)
    insert_after = set()

    for i, line in enumerate(lines):
        if CLOSE_BRACE.match(line):
            brace_indent = line_indent(line)
            j = sibling_if_after(lines, i)
            if j >= 0 and line_indent(lines[j]) == brace_indent:
                if not has_blank_between(lines, i, j):
                    insert_after.add(i)
            continue

        match = IF_START.match(line)
        if not match or "{" in line:
            continue
        if_indent = len(match.group(1))

        if ";" in line.rstrip():
            j = sibling_if_after(lines, i)
            if j >= 0 and line_indent(lines[j]) == if_indent:
                if not has_blank_between(lines, i, j):
                    insert_after.add(i)
            continue

        body_end = i
        k = i + 1
        while k < len(lines):
            if not lines[k].strip() or lines[k].strip().startswith("//"):
                k += 1
                continue
            if line_indent(lines[k]) <= if_indent:
                break
            body_end = k
            k += 1
        if k < len(lines) and IF_START.match(lines[k]) and line_indent(lines[k]) == if_indent:
            if not ELSE.match(lines[k]) and not has_blank_between(lines, body_end, k):
                insert_after.add(body_end)

    if not insert_after:
        return text

    out = []
    for i, line in enumerate(lines):
        out.append(line)
        if i in insert_after:
            out.append("\n")
    result = "".join(out)
    return re.sub(r"\n{3,}", "\n\n", result)


def iter_sources():
    for base in (ROOT / "src", ROOT / "tests"):
        if not base.is_dir():
            continue
        for path in sorted(base.rglob("*")):
            if path.suffix not in {".cpp", ".h", ".hpp"}:
                continue
            if should_skip(path):
                continue
            yield path


def main():
    changed = []
    for path in iter_sources():
        orig = path.read_text(encoding="utf-8", errors="replace")
        new = format_text(orig)
        if new != orig:
            path.write_text(new, encoding="utf-8")
            changed.append(str(path.relative_to(ROOT)))
    print("updated {} files".format(len(changed)))
    for rel in changed:
        print(" ", rel)
    return 0


if __name__ == "__main__":
    sys.exit(main())
