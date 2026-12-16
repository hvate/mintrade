#!/usr/bin/env python3
"""Apply all project C++ formatting rules (src/ + tests/)."""

from __future__ import print_function

import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent

STEPS = [
    ("headers", [sys.executable, str(ROOT / "add-header-comments.py")]),
    ("fix-inherit-dup", [sys.executable, str(ROOT / "format-fix-inherit-dup.py")]),
    ("fix-class-brace-indent", [sys.executable, str(ROOT / "format-fix-class-brace-indent.py")]),
    ("inherit-colon", [sys.executable, str(ROOT / "format-inherit-colon.py")]),
    ("ctor-init-colon", [sys.executable, str(ROOT / "format-ctor-init-colon.py")]),
    ("access-indent", [sys.executable, str(ROOT / "format-access-indent.py")]),
    ("anon-namespace", [sys.executable, str(ROOT / "format-anon-namespace.py")]),
    ("nested-namespace", [sys.executable, str(ROOT / "format-nested-namespace.py")]),
    ("fn-blank-line", [sys.executable, str(ROOT / "format-fn-blank-line.py")]),
    ("if-single-line", [sys.executable, str(ROOT / "format-if-single-line.py")]),
    ("if-blank-line", [sys.executable, str(ROOT / "format-if-blank-line.py")]),
    ("header-no-blank", [sys.executable, str(ROOT / "format-header-blank.py")]),
    ("ptr-ref-attach", [sys.executable, str(ROOT / "format-ptr-ref-attach.py")]),
    ("comments", [sys.executable, str(ROOT / "format-comments.py")]),
]


def main():
    for name, cmd in STEPS:
        print("=== format-cpp: {} ===".format(name))
        rc = subprocess.call(cmd, cwd=str(ROOT.parent))
        if rc != 0:
            print("format-cpp: step {} failed (exit {})".format(name, rc), file=sys.stderr)
            return rc
    print("=== format-cpp: done ===")
    return 0


if __name__ == "__main__":
    sys.exit(main())
