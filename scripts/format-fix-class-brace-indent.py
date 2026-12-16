#!/usr/bin/env python3
"""Align class/struct declaration indent with the following opening `{` line."""

from __future__ import print_function

import re
import sys

from cpp_format_common import ROOT, iter_cpp_sources

CLASS_HEAD = re.compile(r"^\s*(class|struct)\s+")


def line_indent(line):
    return len(line) - len(line.lstrip(" \t"))


def dedent_line(line, n):
    if not line.strip():
        return line
    stripped = line.lstrip(" ")
    removed = len(line) - len(stripped)
    take = min(n, removed)
    return line[take:]


def fix_text(text):
    lines = text.splitlines(True)
    changed = False
    while True:
        round_changed = False
        i = 0
        while i < len(lines):
            line = lines[i]
            if not CLASS_HEAD.match(line) or "{" in line.rstrip():
                i += 1
                continue
            j = i + 1
            while j < len(lines) and not lines[j].strip():
                j += 1
            if j >= len(lines) or lines[j].strip() != "{":
                i += 1
                continue
            class_ind = line_indent(line)
            brace_ind = line_indent(lines[j])
            if class_ind > brace_ind and (class_ind - brace_ind) % 4 == 0:
                content = line.lstrip(" ")
                nl = "\n" if line.endswith("\n") else ""
                lines[i] = (" " * brace_ind) + content + ("" if content.endswith("\n") else nl)
                if not lines[i].endswith("\n") and line.endswith("\n"):
                    lines[i] += "\n"
                round_changed = True
                changed = True
            i += 1
        if not round_changed:
            break
    return "".join(lines) if changed else text


def main():
    changed = []
    for path in iter_cpp_sources():
        orig = path.read_text(encoding="utf-8", errors="replace")
        new = fix_text(orig)
        if new != orig:
            path.write_text(new, encoding="utf-8")
            changed.append(str(path.relative_to(ROOT)))
    print("fixed {} files".format(len(changed)))
    for rel in changed:
        print(" ", rel)
    return 0


if __name__ == "__main__":
    sys.exit(main())
