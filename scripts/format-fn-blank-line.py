#!/usr/bin/env python3
"""Insert a blank line after each function/method definition closing brace."""

from __future__ import print_function

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

SKIP_DIR_NAMES = {"thirdparty", "node_modules", ".git", "build", "build-ut"}
SKIP_PATH_PARTS = ("/include/", "/v1.", "/v1/", "/x1v", "sipui_20", "/sample.cpp")
SKIP_FILES = {"fakeit.hpp"}

CONTINUATION = re.compile(r"^\s*(else\b|catch\b|case\b|default\b|\})")
ACCESS = re.compile(r"^\s*(public|private|protected)\s*:\s*$")
CLOSE_BRACE = re.compile(r"^\s*\}\s*$")
FUNC_TAIL = re.compile(
    r"\)\s*(const\s*)?(override\s*)?(final\s*)?(noexcept\s*)?(=\s*0\s*)?\s*(\{|;|\s*$)"
)


def should_skip(path):
    s = str(path)
    if path.name in SKIP_FILES:
        return True
    for part in path.parts:
        if part in SKIP_DIR_NAMES:
            return True
    if "/adapters/" in s:
        for part in path.parts:
            if re.match(r"^v\d", part) or re.match(r"^x1v\d", part):
                return True
            if part.startswith("sipui_"):
                return True
    for frag in SKIP_PATH_PARTS:
        if frag in s:
            return True
    return False


def looks_like_function_start(line):
    if ACCESS.match(line):
        return True
    s = line.strip()
    if not s or s.startswith("#") or s.startswith("//") or s.startswith("*"):
        return False
    if CONTINUATION.match(line):
        return False
    if s.startswith("{") or s.startswith("}"):
        return False
    if "~" in s and "(" in s:
        return True
    if "(" not in s:
        return False
    return bool(FUNC_TAIL.search(line))


def format_text(text):
    lines = text.splitlines(True)
    out = []
    for i, line in enumerate(lines):
        out.append(line)
        if not CLOSE_BRACE.match(line):
            continue
        if i + 1 >= len(lines) or not lines[i + 1].strip():
            continue
        brace_indent = len(line) - len(line.lstrip(" \t"))
        j = i + 1
        while j < len(lines) and not lines[j].strip():
            j += 1
        if j >= len(lines):
            continue
        next_line = lines[j]
        next_indent = len(next_line) - len(next_line.lstrip(" \t"))
        if next_indent != brace_indent:
            continue
        if looks_like_function_start(next_line):
            out.append("\n")
    result = "".join(out)
    result = re.sub(r"\n{3,}", "\n\n", result)
    return result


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
