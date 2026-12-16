#!/usr/bin/env python3
"""Remove blank line between copyright header */ and #ifndef / #pragma once."""

from __future__ import print_function

import re
import sys

from cpp_format_common import ROOT, iter_headers

COPYRIGHT_MARK = "2026 Hvate"


def fix_text(text):
    if COPYRIGHT_MARK not in text[:1200]:
        return text
    new = re.sub(
        r"(/\*[^*]*\*+(?:[^/*][^*]*\*+)*/)\n\n(\s*(?:#ifndef|#pragma\s+once))",
        r"\1\n\2",
        text,
        count=1,
        flags=re.S,
    )
    return new


def main():
    changed = []
    for path in iter_headers():
        orig = path.read_text(encoding="utf-8", errors="replace")
        new = fix_text(orig)
        if new != orig:
            path.write_text(new, encoding="utf-8")
            changed.append(str(path.relative_to(ROOT)))
    print("updated {} files".format(len(changed)))
    for rel in changed:
        print(" ", rel)
    return 0


if __name__ == "__main__":
    sys.exit(main())
