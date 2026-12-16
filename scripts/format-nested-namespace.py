#!/usr/bin/env python3
"""Indent nested namespace blocks to src-cpp-style (4 spaces per level)."""

from __future__ import print_function

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

NS_OPEN = re.compile(r"^(\s*)namespace\s+(\w+)\s*$")


def line_indent(line):
    return len(line) - len(line.lstrip(" \t"))


def add_indent(line, extra):
    if not line.strip():
        return line
    return (" " * extra) + line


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


def namespace_name(line):
    m = NS_OPEN.match(line)
    return m.group(2) if m else None


def find_flat_blocks(lines):
    blocks = []
    i = 0
    while i < len(lines):
        m = NS_OPEN.match(lines[i])
        if not m:
            i += 1
            continue
        j = i + 1
        while j < len(lines) and not lines[j].strip():
            j += 1
        if j >= len(lines) or lines[j].strip() != "{":
            i += 1
            continue
        open_i = j
        close_i = find_close_brace(lines, open_i)
        if close_i is None:
            i += 1
            continue
        base = line_indent(lines[open_i])
        k = open_i + 1
        while k < len(lines) and not lines[k].strip():
            k += 1
        if k < close_i and line_indent(lines[k]) == base:
            blocks.append((i, open_i, close_i, namespace_name(lines[i])))
        i = close_i + 1
    return blocks


def fix_one_block(lines, ns_i, open_i, close_i, ns_name):
    base = line_indent(lines[open_i])
    changed = False

    # `{` 后不要空行
    if open_i + 1 < close_i and not lines[open_i + 1].strip():
        del lines[open_i + 1]
        changed = True
        close_i -= 1

    for j in range(open_i + 1, close_i):
        if lines[j].strip():
            lines[j] = add_indent(lines[j], 4)
            changed = True

    close_line = lines[close_i]
    stripped = close_line.strip()
    if stripped == "}" or stripped.startswith("} //"):
        nl = "\n" if close_line.endswith("\n") else ""
        indent = close_line[: len(close_line) - len(close_line.lstrip(" \t"))]
        if stripped == "}":
            lines[close_i] = indent + "} // namespace " + ns_name + nl
            changed = True
    return changed


def strip_blank_after_namespace_brace(lines):
    """Remove blank line immediately after any namespace `{`."""
    changed = False
    i = 0
    while i < len(lines):
        stripped = lines[i].strip()
        is_ns = stripped == "namespace" or re.match(r"^namespace\s+\w+\s*$", stripped)
        if is_ns:
            j = i + 1
            while j < len(lines) and not lines[j].strip():
                j += 1
            if j < len(lines) and lines[j].strip() == "{":
                if j + 1 < len(lines) and not lines[j + 1].strip():
                    del lines[j + 1]
                    changed = True
                    continue
        i += 1
    return changed


def format_text(text):
    lines = text.splitlines(True)
    changed = False
    while strip_blank_after_namespace_brace(lines):
        changed = True
    while True:
        blocks = find_flat_blocks(lines)
        if not blocks:
            break
        ns_i, open_i, close_i, ns_name = max(blocks, key=lambda b: b[1])
        if fix_one_block(lines, ns_i, open_i, close_i, ns_name):
            changed = True
        else:
            break
    if not changed:
        return text
    result = "".join(lines)
    return re.sub(r"\n{3,}", "\n\n", result)


def main():
    from cpp_format_common import iter_cpp_sources

    changed = []
    for path in iter_cpp_sources():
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
