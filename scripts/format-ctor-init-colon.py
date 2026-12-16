#!/usr/bin/env python3
"""Indent constructor member-initializer lists.

Rule (see src/core/pricer/bar_t.cpp, src/core/db/filesys/journal_t.cpp):
  bar_t::bar_t(...)
    : entry_i(time), ...
  {
  }

  journal_t::journal_t(...)
    : journal_i(type),
      dir_(dir),
      writer_(dir, type->tag()),
      latest_(_find_latest(dir, type))
  {
  }

- Line starting with `:`: declarator_indent + 2
- Continuation items (not starting with `:`): colon_indent + 2
  (same column as the first token after `: `)

Skips inheritance continuations (`: public` / `: private` / `: protected`).
Leaves nested argument/expression continuations alone (paren/brace balance > 0).
"""

from __future__ import print_function

import re
import sys

from cpp_format_common import ROOT, iter_cpp_sources

INIT_COLON = re.compile(r"^(\s+):(?!\s*(?:public|private|protected)\b)(.*)$")
INHERIT_COLON = re.compile(r"^\s+:\s*(?:public|private|protected)\b")
# Member / base initializer: optional this->, then name (possibly qualified / template), then ( or {
INIT_ITEM = re.compile(
    r"^\s+(?:this->)?[~]?[A-Za-z_][\w:]*(?:\s*<[^;{()]*>)?\s*[({]"
)


def line_indent(line):
    return len(line) - len(line.lstrip(" \t"))


def prev_nonblank(lines, idx):
    j = idx - 1
    while j >= 0:
        if lines[j].strip():
            return j
        j -= 1
    return None


def line_newline(line):
    if line.endswith("\r\n"):
        return "\r\n"
    if line.endswith("\n"):
        return "\n"
    if line.endswith("\r"):
        return "\r"
    return ""


def paren_brace_balance(s):
    """Net open count of () and {} (heuristic; ignores strings)."""
    bal = 0
    for ch in s:
        if ch in "({":
            bal += 1
        elif ch in ")}":
            bal -= 1
    return bal


def reindent(line, want):
    nl = line_newline(line)
    body = line[: len(line) - len(nl)] if nl else line
    content = body.lstrip(" \t")
    return (" " * want) + content + nl


def fix_colon_line(line, prev_line):
    """Rewrite init-list colon indent if applicable; else return line unchanged."""
    if INHERIT_COLON.match(line):
        return line
    m = INIT_COLON.match(line.rstrip("\n\r"))
    if not m:
        return line
    if not prev_line.rstrip().endswith(")"):
        return line
    want = line_indent(prev_line) + 2
    rest = m.group(2)
    nl = line_newline(line)
    return (" " * want) + ":" + rest + nl


def is_ctor_init_colon(line, prev_line):
    if INHERIT_COLON.match(line):
        return False
    if not INIT_COLON.match(line.rstrip("\n\r")):
        return False
    return bool(prev_line.rstrip().endswith(")"))


def fix_init_list_block(lines, colon_idx):
    """Fix colon line and following init-list continuation indents in place.

    Returns (end_idx_exclusive, changed).
    """
    changed = False
    line = lines[colon_idx]
    pj = prev_nonblank(lines, colon_idx)
    prev = lines[pj] if pj is not None else ""
    new_colon = fix_colon_line(line, prev)
    if new_colon != line:
        lines[colon_idx] = new_colon
        changed = True
        line = new_colon

    m = INIT_COLON.match(line.rstrip("\n\r"))
    if not m:
        return colon_idx + 1, changed

    colon_indent = line_indent(line)
    want = colon_indent + 2
    balance = paren_brace_balance(m.group(2))
    j = colon_idx + 1
    while j < len(lines):
        cont = lines[j]
        stripped = cont.strip()
        if not stripped:
            break
        if stripped.startswith("{"):
            break
        if balance > 0:
            balance += paren_brace_balance(stripped)
            j += 1
            continue
        if not INIT_ITEM.match(cont):
            break
        new_cont = reindent(cont, want)
        if new_cont != cont:
            lines[j] = new_cont
            changed = True
        balance += paren_brace_balance(stripped)
        j += 1
        if not stripped.endswith(","):
            break
    return j, changed


def format_text(text):
    lines = text.splitlines(True)
    out = list(lines)
    changed = False
    i = 0
    while i < len(out):
        pj = prev_nonblank(out, i)
        prev = out[pj] if pj is not None else ""
        if is_ctor_init_colon(out[i], prev):
            end, block_changed = fix_init_list_block(out, i)
            if block_changed:
                changed = True
            i = end
            continue
        i += 1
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
