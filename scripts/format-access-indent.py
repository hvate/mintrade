#!/usr/bin/env python3
"""Indent public/private/protected one level inside class/struct bodies."""

from __future__ import print_function

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

SKIP_DIR_NAMES = {"thirdparty", "node_modules", ".git", "build", "build-ut"}
SKIP_FILES = {"fakeit.hpp"}

CLASS_HEAD = re.compile(r"^\s*(class|struct)\s+[\w:<>,\s&*~]+")
ACCESS = re.compile(r"^(public|private|protected)\s*:\s*$")


def should_skip(path):
    if path.name in SKIP_FILES:
        return True
    for part in path.parts:
        if part in SKIP_DIR_NAMES:
            return True
        if part.startswith("sipui_"):
            return True
        if re.match(r"^v\d", part) or re.match(r"^x1v\d", part) or re.match(r"^l2v\d", part):
            return True
    if "/include/" in str(path) and "/adapters/" in str(path):
        return True
    return False


def add_indent(line, extra):
    if not line.strip():
        return line
    return (" " * extra) + line


def line_indent(line):
    return len(line) - len(line.lstrip(" \t"))


def strip_nl(s):
    return s.rstrip("\n\r")


def with_nl(s, template):
    return s + ("\n" if template.endswith("\n") else "")


def find_open_brace(lines, start):
    i = start
    while i < len(lines):
        if "{" in lines[i]:
            return i
        if ";" in lines[i] and "{" not in lines[i]:
            return None
        i += 1
    return None


def find_close_brace(lines, open_idx):
    open_indent = line_indent(lines[open_idx])
    depth = 0
    for i in range(open_idx, len(lines)):
        depth += lines[i].count("{")
        depth -= lines[i].count("}")
        if depth == 0 and i > open_idx:
            if line_indent(lines[i]) == open_indent:
                return i
    return None


def brace_depth_at_start(lines, open_idx, idx):
    depth = 0
    for i in range(open_idx, idx):
        depth += lines[i].count("{")
        depth -= lines[i].count("}")
    return depth


def fix_class_block(lines, open_idx, close_idx):
    base = line_indent(lines[open_idx])
    needs = False
    for i in range(open_idx + 1, close_idx):
        if brace_depth_at_start(lines, open_idx, i) != 1:
            continue
        body = strip_nl(lines[i]).strip()
        if ACCESS.match(body) and line_indent(lines[i]) == base:
            needs = True
            break
    if not needs:
        return False

    changed = False
    for i in range(open_idx + 1, close_idx):
        raw = lines[i]
        if not raw.strip():
            continue
        ind = line_indent(raw)
        body = strip_nl(raw).strip()
        if ACCESS.match(body) and ind == base:
            lines[i] = with_nl(" " * (base + 4) + body, raw)
            changed = True
        elif ind > base and not body.startswith("#"):
            lines[i] = add_indent(raw, 4)
            changed = True
    return changed


def fix_nested_classes(lines, start, end):
    changed = False
    i = start
    while i < end:
        if CLASS_HEAD.match(lines[i]):
            open_idx = find_open_brace(lines, i)
            if open_idx is None or open_idx >= end:
                i += 1
                continue
            close_idx = find_close_brace(lines, open_idx)
            if close_idx is None or close_idx > end:
                i += 1
                continue
            if fix_nested_classes(lines, open_idx + 1, close_idx):
                changed = True
            if fix_class_block(lines, open_idx, close_idx):
                changed = True
            i = close_idx + 1
            continue
        i += 1
    return changed


def format_text(text):
    lines = text.splitlines(True)
    if fix_nested_classes(lines, 0, len(lines)):
        return "".join(lines)
    return text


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
