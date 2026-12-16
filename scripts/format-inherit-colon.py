#!/usr/bin/env python3
"""Ensure space before inheritance colon: `class foo : public bar`."""

from __future__ import print_function

import re
import sys

from cpp_format_common import ROOT, iter_cpp_sources

# Non-greedy name; only normalize `:public` → ` : public` (never rewrite tail).
FIX = re.compile(
    r"((?:class|struct)\s+(?:[\w:<>,\s&*~]|::)+?)\s*:(\s*)(public|private|protected)\b"
)


def fix_line(line):
    def repl(m):
        name = m.group(1).rstrip()
        sp = m.group(2)
        access = m.group(3)
        if sp == "":
            return name + " : " + access + line[m.end() :]
        if sp == " ":
            return name + " : " + access + line[m.end() :]
        return m.group(0)

    return FIX.sub(repl, line, count=1)


def format_text(text):
    lines = text.splitlines(True)
    out = []
    changed = False
    for line in lines:
        new = fix_line(line)
        if new != line:
            changed = True
        out.append(new)
    return "".join(out) if changed else text


def main():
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
