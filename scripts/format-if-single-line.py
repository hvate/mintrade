#!/usr/bin/env python3
"""Join if blocks whose body is a single one-line statement onto the if line.

    if (cond)            ->   if (cond) return x;
    {                         if (cond) add(x);
        return x;             if (cond) continue;
    }

Only applies when: the condition fits on the if line, the block holds exactly one
statement on one line (an optional trailing // comment is kept), no `else` follows,
and the joined line is at most MAX_COLUMNS wide. Bodies that open a nested statement
(if/for/while/switch/...) or contain braces keep their braces, as do `else if`
branches and multi-line conditions. Line endings (CRLF) are preserved.
See docs/CPP_STYLE.md.
"""

from __future__ import print_function

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))

from cpp_format_common import iter_cpp_sources  # noqa: E402

IF_LINE = re.compile(r"^(?P<indent>[ \t]*)if\s*\((?P<rest>.*)$")
STATEMENT_LINE = re.compile(r"^[ \t]*(?P<stmt>\S.*?;)[ \t]*(?P<comment>//.*)?$")
# 块里这些开头的不合并：嵌套语句、预处理、标签、注释
NESTED_START = re.compile(r"^(if|else|for|while|do|switch|try|catch|case|default)\b|^(#|//|/\*)")
MAX_COLUMNS = 160


def _split_eol(line):
    if line.endswith("\r\n"):
        return line[:-2], "\r\n"
    if line.endswith("\n"):
        return line[:-1], "\n"
    return line, ""


def _condition_closes_at_end(rest):
    """`rest` follows `if (`; True if the paren opened there closes at the last char."""
    depth = 1
    quote = None
    i = 0
    while i < len(rest):
        c = rest[i]
        if quote:
            if c == "\\":
                i += 2
                continue
            if c == quote:
                quote = None
        elif c in "\"'":
            quote = c
        elif c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                return i == len(rest) - 1
        i += 1
    return False


def _ends_outside_literal(stmt):
    """True if `stmt` does not end inside a string / char literal (so a following // is a real comment)."""
    quote = None
    i = 0
    while i < len(stmt):
        c = stmt[i]
        if quote:
            if c == "\\":
                i += 2
                continue
            if c == quote:
                quote = None
        elif c in "\"'":
            quote = c
        i += 1
    return quote is None


def find_single_statement_ifs(bodies):
    """Yield (if_index, joined_body_without_eol) for every block that should be joined."""
    n = len(bodies)
    for i in range(n - 3):
        line = bodies[i].rstrip()
        m = IF_LINE.match(line)
        if not m or line.endswith("\\"):
            continue
        if not _condition_closes_at_end(m.group("rest")):
            continue
        indent = m.group("indent")
        if bodies[i + 1].rstrip() != indent + "{" or bodies[i + 3].rstrip() != indent + "}":
            continue
        body = bodies[i + 2].rstrip()
        r = STATEMENT_LINE.match(body)
        if not r or not body.startswith(indent) or len(body) - len(body.lstrip()) <= len(indent):
            continue
        stmt = r.group("stmt")
        if NESTED_START.match(stmt) or "{" in stmt or "}" in stmt or body.endswith("\\"):
            continue
        comment = r.group("comment")
        if not _ends_outside_literal(stmt):
            # 切分点落在字符串里（如 "a;// b"）：整行当语句，没有行尾注释
            stmt, comment = body.strip(), None
            if not stmt.endswith(";") or not _ends_outside_literal(stmt):
                continue
        j = i + 4
        while j < n and not bodies[j].strip():
            j += 1
        if j < n and re.match(r"^\s*else\b", bodies[j]):
            continue
        k = i - 1
        while k >= 0 and not bodies[k].strip():
            k -= 1
        if k >= 0 and bodies[k].strip() == "else":
            continue
        joined = "{} {}".format(line, stmt)
        if comment:
            joined += "  " + comment.rstrip()
        if len(joined) > MAX_COLUMNS:
            continue
        yield i, joined


def transform(text):
    """Return (new_text, count)."""
    lines = text.splitlines(True)
    parts = [_split_eol(line) for line in lines]
    bodies = [p[0] for p in parts]
    out = []
    count = 0
    skip_until = -1
    joins = dict(find_single_statement_ifs(bodies))
    for i, (body, eol) in enumerate(parts):
        if i <= skip_until:
            continue
        if i in joins:
            out.append(joins[i] + parts[i + 3][1])
            skip_until = i + 3
            count += 1
            continue
        out.append(body + eol)
    return "".join(out), count


def main(argv):
    check = "--check" in argv
    paths = [Path(a) for a in argv if not a.startswith("--")]
    sources = []
    for p in paths:
        sources.extend([p] if p.is_file() else list(iter_cpp_sources(p)))
    if not paths:
        sources = list(iter_cpp_sources())

    total = 0
    for path in sources:
        raw = path.read_bytes()
        text = raw.decode("utf-8")
        new_text, count = transform(text)
        if not count:
            continue
        total += count
        if check:
            print("{}: {} single-statement if(s) not on one line".format(path, count))
        else:
            path.write_bytes(new_text.encode("utf-8"))
    print("format-if-single-line: {} block(s) {}".format(total, "found" if check else "joined"))
    return 1 if (check and total) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
