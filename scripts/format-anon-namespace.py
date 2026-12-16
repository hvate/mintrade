#!/usr/bin/env python3
"""Normalize anonymous namespace: no blank after {, 4-space body, } // namespace."""

from __future__ import print_function

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

from cpp_format_common import iter_cpp_sources, should_skip  # noqa: E402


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


def is_anonymous_namespace(lines, i):
    if lines[i].strip() != "namespace":
        return False
    j = i + 1
    while j < len(lines) and not lines[j].strip():
        j += 1
    return j < len(lines) and lines[j].strip() == "{"


def fix_anonymous_namespaces(text):
    lines = text.splitlines(True)
    changed = False
    i = 0
    while i < len(lines):
        if not is_anonymous_namespace(lines, i):
            i += 1
            continue

        j = i + 1
        while j < len(lines) and not lines[j].strip():
            j += 1
        open_i = j
        close_i = find_close_brace(lines, open_i)
        if close_i is None:
            i += 1
            continue

        base = line_indent(lines[open_i])

        # `{` 后不要空行
        if open_i + 1 < close_i and not lines[open_i + 1].strip():
            del lines[open_i + 1]
            changed = True
            close_i -= 1

        needs_indent = False
        for k in range(open_i + 1, close_i):
            if lines[k].strip() and line_indent(lines[k]) == base:
                needs_indent = True
                break

        if needs_indent:
            for k in range(open_i + 1, close_i):
                if lines[k].strip():
                    lines[k] = add_indent(lines[k], 4)
            changed = True

        close_line = lines[close_i]
        stripped = close_line.strip()
        if stripped == "}" or stripped == "};":
            nl = "\n" if close_line.endswith("\n") else ""
            indent = close_line[: len(close_line) - len(close_line.lstrip(" \t"))]
            suffix = ";" if stripped == "};" else ""
            lines[close_i] = indent + "} // namespace" + suffix + nl
            changed = True

        i = close_i + 1

    if not changed:
        return text
    result = "".join(lines)
    return re.sub(r"\n{3,}", "\n\n", result)


def main():
    changed = []
    for path in iter_cpp_sources():
        orig = path.read_text(encoding="utf-8", errors="replace")
        new = fix_anonymous_namespaces(orig)
        if new != orig:
            path.write_text(new, encoding="utf-8")
            changed.append(str(path.relative_to(ROOT)))
    print("updated {} files".format(len(changed)))
    for rel in changed:
        print(" ", rel)
    return 0


if __name__ == "__main__":
    sys.exit(main())
