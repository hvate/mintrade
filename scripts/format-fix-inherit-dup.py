#!/usr/bin/env python3
"""Remove duplicate base-class lines left by a buggy format-inherit-colon run."""

from __future__ import print_function

import re
import sys

from cpp_format_common import ROOT, iter_cpp_sources

INHERIT = re.compile(
    r"^\s*(?:class|struct)\s+.+?\s*:\s*(?:public|private|protected)\s+(.+?)\s*$"
)


def fix_text(text):
    lines = text.splitlines(True)
    out = []
    changed = False
    i = 0
    while i < len(lines):
        line = lines[i]
        if i + 1 < len(lines):
            m = INHERIT.match(line.rstrip("\n\r"))
            if m:
                base = m.group(1).strip()
                nxt = lines[i + 1].strip()
                nxt2 = lines[i + 2].strip() if i + 2 < len(lines) else ""
                if nxt == base and nxt2.startswith("{"):
                    changed = True
                    out.append(line)
                    i += 2
                    continue
        out.append(line)
        i += 1
    return "".join(out) if changed else text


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
