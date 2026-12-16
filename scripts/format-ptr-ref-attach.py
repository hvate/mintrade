#!/usr/bin/env python3
"""Attach &/* to the type: `const msg_t& msg`, `msg_t* ptr` (not `msg_t & msg`)."""

from __future__ import print_function

import re
import sys

from cpp_format_common import ROOT, iter_cpp_sources

# Primitives / common aliases treated as types for pointer/ref attachment.
_TYPE_KEYWORDS = frozenset(
    {
        "auto",
        "bool",
        "char",
        "char16_t",
        "char32_t",
        "double",
        "float",
        "int",
        "long",
        "short",
        "signed",
        "unsigned",
        "void",
        "wchar_t",
        "size_t",
        "ssize_t",
        "ptrdiff_t",
        "intptr_t",
        "uintptr_t",
        "int8_t",
        "int16_t",
        "int32_t",
        "int64_t",
        "uint8_t",
        "uint16_t",
        "uint32_t",
        "uint64_t",
        "time_t",
        "off_t",
        "FILE",
        "string",
        "wstring",
        "u_char",
        "u_int",
        "u_long",
    }
)

_CV_TYPE_PREFIX = frozenset(
    {"const", "volatile", "typename", "struct", "class", "enum", "unsigned", "signed", "long", "short"}
)

_DECL_KEYWORDS = re.compile(
    r"(?:^|[\s(;,{}])(?:static|extern|virtual|inline|constexpr|consteval|constinit|"
    r"friend|typedef|register|mutable|explicit|typename|template|const|volatile)\s*$"
)

# Cast / template close: `T *>` / `T &>` → `T*>` / `T&>`
_CAST_CLOSE = re.compile(r"(\w|>)\s+([*&]+)\s*>")

# Type (optional simple template args) then spaces then &/* then optional spaces + continuation.
# Template nesting limited to one level of `<...>` (covers shared_ptr<T>, map<K,V> without nested <>).
_TYPE_PTRREF = re.compile(
    r"(?P<type>"
    r"(?:(?:const|volatile|typename|struct|class|enum|unsigned|signed|long|short)\s+)*"
    r"(?:"
    r"auto|bool|char|char16_t|char32_t|double|float|int|long|short|signed|unsigned|void|wchar_t|"
    r"size_t|ssize_t|ptrdiff_t|intptr_t|uintptr_t|"
    r"int8_t|int16_t|int32_t|int64_t|uint8_t|uint16_t|uint32_t|uint64_t|"
    r"time_t|off_t|FILE|string|wstring|u_char|u_int|u_long|"
    r"[A-Za-z_][\w]*(?:::[A-Za-z_][\w]*)*"
    r")"
    r"(?:\s*<[^;{}()<>=]*>)?"
    r")"
    r"\s+"
    r"(?P<ops>(?:[&*]\s*)+[&*]|[&*]+)"
    r"(?P<sp>\s*)"
    r"(?P<after>"
    r"operator\b|[A-Za-z_~]|const\b|volatile\b|[&*]|[)>,;={]"
    r")"
)


def _base_type_name(type_text):
    """Last identifier in a type phrase (ignore leading cv / struct / etc.)."""
    parts = type_text.replace("\t", " ").split()
    if not parts:
        return ""
    # Drop leading cv/width keywords already in the phrase.
    i = 0
    while i < len(parts) and parts[i] in _CV_TYPE_PREFIX:
        i += 1
    if i >= len(parts):
        return parts[-1]
    name = parts[i]
    # Strip trailing template args for classification: `vector<int>` → `vector`
    if "<" in name:
        name = name.split("<", 1)[0]
    return name


def _looks_like_type(type_text):
    """Heuristic: prefer real types over values (e.g. pRspInfo && … must stay untouched)."""
    name = _base_type_name(type_text)
    if not name:
        return False
    if name in _TYPE_KEYWORDS:
        return True
    if name.endswith(("_t", "_i", "_type", "_ptr", "_PTR", "Type", "Handler", "Field")):
        return True
    if "::" in type_text:
        return True
    # LeadingUpper / SCREAMING_SNAKE (L2DFITC_MARKET_DATA, EES_OrderCxled) — not pRspInfo.
    if re.match(r"^[A-Z][A-Za-z0-9_]*$", name):
        return True
    return False


def _decl_context(code, type_start):
    """True when `Type &/*` is a declaration/cast type, not `a * b` / `a & b`."""
    pre = code[:type_start].rstrip()
    if not pre:
        return True
    # Member access / pointer member — binary operand, not a type declarator.
    if pre.endswith(".") or pre.endswith("->"):
        return False
    # `operator&` / `operator*`
    if pre.endswith("operator"):
        return False
    ch = pre[-1]
    if ch in "(,;{}~":
        return True
    if _DECL_KEYWORDS.search(pre):
        return True
    # inheritance / bitfield / ternary — deny bare `:`
    if ch == ":":
        return False
    return False


def _normalize_ops(ops):
    return "".join(ch for ch in ops if ch in "*&")


def _spacing_before_after(ops, after):
    """Space between Type&/* and the next token when it is a name / cv / operator."""
    if after[0] in "*&":
        return ""
    if after[0] in ")>,;={":
        return ""
    if after.startswith("operator") or after[0].isalpha() or after[0] == "_":
        return " "
    if after[0] == "~":
        return " "
    return " "


def _fix_code_segment(code):
    """Rewrite one code segment (no strings / comments)."""
    if not code or ("*" not in code and "&" not in code):
        return code

    # 1) Cast / template closes: `place_order_t *>` → `place_order_t*>`
    prev = None
    while prev != code:
        prev = code
        code = _CAST_CLOSE.sub(r"\1\2>", code)

    # 2) Declaration-style `Type & x` / `Type *x`
    out = []
    pos = 0
    for m in _TYPE_PTRREF.finditer(code):
        type_text = m.group("type")
        if not _looks_like_type(type_text):
            continue
        if not _decl_context(code, m.start("type")):
            continue
        # Skip if already attached with correct spacing (no space before ops).
        # Match always has \\s+ before ops, so always a candidate.
        ops = _normalize_ops(m.group("ops"))
        after = m.group("after")
        # If `after` is more * or &, fold into ops when match split them — already in ops.
        sp = _spacing_before_after(ops, after)
        replacement = type_text.rstrip() + ops + sp + after
        out.append(code[pos : m.start()])
        out.append(replacement)
        pos = m.end()
    out.append(code[pos:])
    return "".join(out)


def _split_preserving_strings_comments(line):
    """Yield (is_code, text) pieces for one line (// and /* */ / strings protected)."""
    i = 0
    n = len(line)
    buf = []
    mode = "code"  # code | squote | dquote | line_comment | block_comment

    def flush(kind):
        if not buf:
            return
        yield_pieces.append((kind == "code", "".join(buf)))
        buf[:] = []

    yield_pieces = []
    while i < n:
        ch = line[i]
        nxt = line[i + 1] if i + 1 < n else ""
        if mode == "code":
            if ch == '"' and not (len(buf) and buf[-1] == "\\"):
                flush("code")
                mode = "dquote"
                buf.append(ch)
                i += 1
                continue
            if ch == "'" and not (len(buf) and buf[-1] == "\\"):
                flush("code")
                mode = "squote"
                buf.append(ch)
                i += 1
                continue
            if ch == "/" and nxt == "/":
                flush("code")
                mode = "line_comment"
                buf.append(ch)
                i += 1
                continue
            if ch == "/" and nxt == "*":
                flush("code")
                mode = "block_comment"
                buf.append(ch)
                i += 1
                continue
            buf.append(ch)
            i += 1
            continue
        if mode == "dquote":
            buf.append(ch)
            if ch == "\\" and i + 1 < n:
                buf.append(line[i + 1])
                i += 2
                continue
            if ch == '"':
                flush("str")
                mode = "code"
            i += 1
            continue
        if mode == "squote":
            buf.append(ch)
            if ch == "\\" and i + 1 < n:
                buf.append(line[i + 1])
                i += 2
                continue
            if ch == "'":
                flush("str")
                mode = "code"
            i += 1
            continue
        if mode == "line_comment":
            buf.append(ch)
            i += 1
            continue
        if mode == "block_comment":
            buf.append(ch)
            if ch == "*" and nxt == "/":
                buf.append(nxt)
                i += 2
                flush("comment")
                mode = "code"
                continue
            i += 1
            continue
    flush(mode if mode == "code" else "other")
    return yield_pieces


def fix_line(line):
    pieces = _split_preserving_strings_comments(line)
    if len(pieces) == 1 and pieces[0][0]:
        return _fix_code_segment(line)
    out = []
    for is_code, text in pieces:
        if is_code:
            out.append(_fix_code_segment(text))
        else:
            out.append(text)
    return "".join(out)


def format_text(text):
    lines = text.splitlines(True)
    out = []
    changed = False
    in_block = False
    for line in lines:
        # Track block comments that span lines so we don't format insides.
        if in_block:
            out.append(line)
            if "*/" in line:
                in_block = False
            continue
        # Crude: if line opens /* without close, next lines are comment-only until */
        # Still run fix_line — it protects /* */ on one line; multi-line handled here.
        stripped = line.lstrip()
        if stripped.startswith("/*") and "*/" not in line:
            in_block = True
            out.append(line)
            continue
        if stripped.startswith("*") and not stripped.startswith("*=") and "*/" not in stripped:
            # Likely continuation of block comment (copyright style) — leave alone.
            # But `*ptr =` statements are indented code starting with `*`.
            # Only skip when previous in_block; here use: line matches `^\s*\*[^*/]`
            # after we already handle in_block. For `  * foo` copyright, first line
            # had `/*`. Continuations set in_block. Good.
            pass
        new = fix_line(line)
        if new != line:
            changed = True
        out.append(new)
        if "/*" in line and "*/" not in line[line.find("/*") + 2 :]:
            # opened block comment mid-line without close
            if not _line_closes_block(line):
                in_block = True
    return "".join(out) if changed else text


def _line_closes_block(line):
    i = 0
    while True:
        start = line.find("/*", i)
        if start < 0:
            return True
        end = line.find("*/", start + 2)
        if end < 0:
            return False
        i = end + 2


def find_violations(text):
    """Return list of (lineno, snippet) for remaining Type & / Type * style issues."""
    hits = []
    lines = text.splitlines()
    in_block = False
    for i, line in enumerate(lines, 1):
        if in_block:
            if "*/" in line:
                in_block = False
            continue
        stripped = line.lstrip()
        if stripped.startswith("/*") and "*/" not in line:
            in_block = True
            continue
        # Detect by seeing whether format would change the line.
        fixed = fix_line(line)
        if fixed != line:
            hits.append((i, line.rstrip()[:120]))
            continue
        # Also catch already-missed cast form if fix_line is no-op due to bugs
        code = line.split("//")[0]
        if _CAST_CLOSE.search(re.sub(r'"(?:\\.|[^"\\])*"', '""', code)):
            # Would have been fixed — if still present, record
            if _CAST_CLOSE.search(code) and fix_line(line) == line:
                hits.append((i, line.rstrip()[:120]))
    return hits


def main():
    check_only = "--check" in sys.argv
    changed = []
    violations = []
    for path in iter_cpp_sources():
        orig = path.read_text(encoding="utf-8", errors="replace")
        new = format_text(orig)
        if check_only:
            for ln, snip in find_violations(orig):
                violations.append((str(path.relative_to(ROOT)), ln, snip))
            continue
        if new != orig:
            path.write_text(new, encoding="utf-8")
            changed.append(str(path.relative_to(ROOT)))
    if check_only:
        print("ptr-ref-attach violations: {}".format(len(violations)))
        for rel, ln, snip in violations[:40]:
            print("  {}:{}: {}".format(rel, ln, snip))
        if len(violations) > 40:
            print("  ... and {} more".format(len(violations) - 40))
        return 1 if violations else 0
    print("updated {} files".format(len(changed)))
    for rel in changed:
        print(" ", rel)
    return 0


if __name__ == "__main__":
    sys.exit(main())
