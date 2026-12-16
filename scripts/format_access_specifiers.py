#!/usr/bin/env python3
"""
Normalize C++ class/struct access specifier indentation and closing-brace alignment.

Access specifiers:
  class foo {
      public:      // block_open_indent + 4
          member;  // access_indent + 4
          type fn() const
          {        // member indent (inline method opening brace)
              return x;  // member + 4
          }
  };

Closing-brace alignment:
  For any multiline block, closing `}`, `};`, or `},` aligns with the line
  containing the matching opening `{` (declaration line or standalone `{` line).
  Applies to namespace, struct/class/enum, and inline method bodies.
  Preprocessor and comment lines are skipped; braces inside string literals ignored.
"""

import re
import sys
from pathlib import Path

CLOSE_THEN_OPEN_RE = re.compile(r"^(else|catch|while)\b")
ACCESS_RE = re.compile(r"^(public|private|protected):\s*(//.*)?$")
CLOSE_BRACE_RE = re.compile(r"^}\s*;?\s*(//.*)?$")
PREPROCESSOR_RE = re.compile(
    r"^(#|#pragma|#endif|#else|#elif|#if\b|#ifdef|#ifndef|#include|#define|#undef)"
)
NESTED_DECL_RE = re.compile(r"^(template\s*<.*>\s*)?(class|struct|union|enum)\b")
NESTED_DECL_START_RE = re.compile(
    r"^(template\s*<.*>\s*)?(class|struct|union|enum)(\s+class)?\b"
)
ENUM_KW_RE = re.compile(r"^enum\b")
ENUM_OPEN_LINE_RE = re.compile(r"^enum\s*\{\s*$")
ENUM_CLOSE_RE = re.compile(r"^}(?:\s*(\w+)\s*)?;\s*(//.*)?$")
FRIEND_RE = re.compile(r"^friend\b")
USING_RE = re.compile(r"^using\b")
TYPEDEF_RE = re.compile(r"^typedef\b")
STATIC_ASSERT_RE = re.compile(r"^static_assert\b")


def is_access_line(stripped):
    return bool(ACCESS_RE.match(stripped))


def is_comment_line(stripped):
    return (
        stripped.startswith("//")
        or stripped.startswith("/*")
        or stripped.startswith("*")
        or stripped.startswith("/**")
    )


def line_indent(line):
    return len(line) - len(line.lstrip(" "))


def set_indent(line, indent):
    stripped = line.lstrip(" ")
    if not stripped:
        return line
    return " " * indent + stripped


def should_skip_brace_scan(stripped):
    if not stripped:
        return True
    if is_comment_line(stripped):
        return True
    return bool(PREPROCESSOR_RE.match(stripped))


def strip_strings_for_brace_scan(text):
    """Remove string/char literal contents so brace counting ignores them."""
    result = []
    i = 0
    while i < len(text):
        c = text[i]
        if c == '"':
            result.append(" ")
            i += 1
            while i < len(text):
                if text[i] == "\\":
                    result.extend("  ")
                    i += 2
                    continue
                if text[i] == '"':
                    result.append(" ")
                    i += 1
                    break
                result.append(" ")
                i += 1
        elif c == "'":
            result.append(" ")
            i += 1
            while i < len(text):
                if text[i] == "\\":
                    result.extend("  ")
                    i += 2
                    continue
                if text[i] == "'":
                    result.append(" ")
                    i += 1
                    break
                result.append(" ")
                i += 1
        else:
            result.append(c)
            i += 1
    return "".join(result)


def align_closing_braces(lines):
    """
    Reindent closing `}`, `};`, or `},` to match the indent of their opening `{`.
    Skips preprocessor and comment lines; ignores braces inside string literals.
    """
    stack = []
    changed = False
    for i, line in enumerate(lines):
        stripped = line.lstrip(" ")
        if should_skip_brace_scan(stripped):
            continue
        scan = strip_strings_for_brace_scan(stripped)
        j = 0
        while j < len(scan):
            c = scan[j]
            if c == "{":
                stack.append(line_indent(line))
                j += 1
            elif c == "}":
                if not stack:
                    j += 1
                    continue
                expected = stack.pop()
                if line_indent(line) != expected:
                    lines[i] = set_indent(stripped, expected)
                    stripped = lines[i].lstrip(" ")
                    changed = True
                rest_after = scan[j + 1 :].lstrip()
                if CLOSE_THEN_OPEN_RE.match(rest_after) and "{" in rest_after:
                    stack.append(expected)
                    j += 1
                    while j < len(scan) and scan[j] != "{":
                        j += 1
                    if j < len(scan):
                        j += 1
                    continue
                j += 1
            else:
                j += 1
    return changed


def find_block_end(lines, open_idx, open_indent):
    depth = 0
    for i in range(open_idx, len(lines)):
        stripped = lines[i].lstrip(" ")
        if should_skip_brace_scan(stripped):
            continue
        depth += stripped.count("{")
        depth -= stripped.count("}")
        if depth == 0 and i > open_idx:
            return i
    return len(lines) - 1


def is_block_opener(stripped):
    return stripped == "{" or stripped.endswith("{")


def find_enum_body_end(lines, open_brace_idx):
    depth = 0
    for i in range(open_brace_idx, len(lines)):
        stripped = lines[i].lstrip(" ")
        if should_skip_brace_scan(stripped):
            continue
        depth += stripped.count("{")
        depth -= stripped.count("}")
        if depth == 0 and i > open_brace_idx:
            return i
    return open_brace_idx


def is_enum_decl(stripped):
    return bool(re.match(r"^enum(\s+class)?\b", stripped))


def is_type_decl(stripped):
    return bool(NESTED_DECL_START_RE.match(stripped))


def is_multiline_type_decl(stripped):
    return is_type_decl(stripped) and not stripped.rstrip().endswith("{")


def next_nonblank_idx(lines, start, end):
    i = start
    while i <= end and not lines[i].strip():
        i += 1
    return i


def normalize_multiline_type_block(lines, decl_idx, decl_indent, end):
    """Align multiline enum/class/struct/union: `{`/`}` at decl_indent, body +4."""
    stripped = lines[decl_idx].lstrip(" ")
    if not is_multiline_type_decl(stripped):
        return decl_idx + 1

    brace_indent = decl_indent
    body_indent = decl_indent + 4
    lines[decl_idx] = set_indent(stripped, decl_indent)

    open_brace_idx = next_nonblank_idx(lines, decl_idx + 1, end)
    if open_brace_idx > end:
        return decl_idx + 1
    brace_stripped = lines[open_brace_idx].lstrip(" ")
    if brace_stripped != "{" and not brace_stripped.startswith("{"):
        return decl_idx + 1

    lines[open_brace_idx] = set_indent("{", brace_indent)
    body_start = open_brace_idx + 1
    close_idx = find_enum_body_end(lines, open_brace_idx)
    if close_idx <= open_brace_idx:
        return decl_idx + 1

    if is_enum_decl(stripped):
        for i in range(body_start, close_idx):
            s = lines[i].lstrip(" ")
            if not s or PREPROCESSOR_RE.match(s):
                continue
            lines[i] = set_indent(lines[i], body_indent)
    else:
        normalize_block(lines, body_start, close_idx - 1, decl_indent)
        fix_member_continuations(lines, body_start, close_idx - 1, decl_indent)

    close_stripped = lines[close_idx].lstrip(" ")
    lines[close_idx] = set_indent(close_stripped, brace_indent)
    return close_idx + 1


def normalize_enum_block(lines, enum_idx, member_indent, end):
    return normalize_multiline_type_block(lines, enum_idx, member_indent, end)


def reindent_member_line(lines, idx, member_indent):
    ind = line_indent(lines[idx])
    if ind < member_indent:
        lines[idx] = set_indent(lines[idx], ind + (member_indent - ind))


def normalize_inline_body(lines, start, end, open_indent):
    """Normalize statements inside an inline method/function body block."""
    body_indent = open_indent + 4
    depth = 0
    i = start
    while i <= end:
        stripped = lines[i].lstrip(" ")
        if not stripped:
            i += 1
            continue
        if PREPROCESSOR_RE.match(stripped):
            i += 1
            continue

        stmt_indent = body_indent + depth * 4

        if depth == 0 and CLOSE_BRACE_RE.match(stripped):
            lines[i] = set_indent(lines[i], open_indent)
            return

        if stripped == "{":
            lines[i] = set_indent(lines[i], stmt_indent)
            depth += 1
            i += 1
            continue

        if stripped.rstrip().endswith("{"):
            lines[i] = set_indent(lines[i], stmt_indent)
            depth += stripped.count("{") - stripped.count("}")
            i += 1
            continue

        if CLOSE_BRACE_RE.match(stripped):
            depth -= 1
            lines[i] = set_indent(lines[i], body_indent + depth * 4)
            i += 1
            continue

        if is_comment_line(stripped):
            lines[i] = set_indent(lines[i], stmt_indent)
            i += 1
            continue

        lines[i] = set_indent(lines[i], stmt_indent)
        i += 1


def is_likely_inline_method_opener(lines, idx):
    j = idx - 1
    while j >= 0:
        stripped = lines[j].lstrip(" ")
        if not stripped:
            j -= 1
            continue
        if PREPROCESSOR_RE.match(stripped):
            return False
        prev = stripped.rstrip()
        return (
            prev.endswith(")")
            or prev.endswith("const")
            or prev.endswith("override")
            or prev.endswith("final")
            or prev.endswith("delete")
            or prev.endswith("default")
        )
    return False


def normalize_block(lines, start, end, open_indent):
    i = start
    while i <= end:
        stripped = lines[i].lstrip(" ")
        if not stripped:
            i += 1
            continue
        if PREPROCESSOR_RE.match(stripped):
            i += 1
            continue

        indent = line_indent(lines[i])

        if CLOSE_BRACE_RE.match(stripped) and indent == open_indent:
            lines[i] = set_indent(lines[i], open_indent)
            return

        if is_access_line(stripped):
            access_indent = open_indent + 4
            lines[i] = set_indent(lines[i], access_indent)
            member_indent = access_indent + 4
            i += 1
            while i <= end:
                s = lines[i].lstrip(" ")
                if not s:
                    i += 1
                    continue
                if PREPROCESSOR_RE.match(s):
                    i += 1
                    continue
                ind = line_indent(lines[i])
                if is_access_line(s):
                    break
                if CLOSE_BRACE_RE.match(s) and ind == open_indent:
                    return
                if is_comment_line(s):
                    reindent_member_line(lines, i, member_indent)
                    i += 1
                    continue
                if ENUM_KW_RE.match(s) or is_multiline_type_decl(s):
                    i = normalize_multiline_type_block(lines, i, member_indent, end)
                    continue
                if s == "{":
                    lines[i] = set_indent(lines[i], member_indent)
                    close = find_block_end(lines, i, member_indent)
                    normalize_inline_body(lines, i + 1, close, member_indent)
                    i = close + 1
                    continue
                if s.rstrip().endswith("{") and not NESTED_DECL_RE.match(s):
                    lines[i] = set_indent(lines[i], member_indent)
                    close = find_block_end(lines, i, member_indent)
                    normalize_inline_body(lines, i + 1, close, member_indent)
                    i = close + 1
                    continue
                if is_block_opener(s) and NESTED_DECL_RE.match(s):
                    lines[i] = set_indent(lines[i], member_indent)
                    if s.rstrip().endswith("{"):
                        close = find_block_end(lines, i, member_indent)
                        normalize_block(lines, i + 1, close - 1, member_indent)
                        fix_member_continuations(lines, i + 1, close - 1, member_indent)
                        i = close + 1
                        continue
                    i += 1
                    continue
                if (
                    FRIEND_RE.match(s)
                    or USING_RE.match(s)
                    or TYPEDEF_RE.match(s)
                    or STATIC_ASSERT_RE.match(s)
                ):
                    lines[i] = set_indent(lines[i], member_indent)
                    i += 1
                    continue

                reindent_member_line(lines, i, member_indent)
                i += 1
            continue

        if stripped == "{":
            close = find_block_end(lines, i, indent)
            if is_likely_inline_method_opener(lines, i):
                lines[i] = set_indent(lines[i], indent)
                normalize_inline_body(lines, i + 1, close, indent)
            else:
                normalize_block(lines, i + 1, close - 1, indent)
            i = close + 1
            continue
        if stripped.rstrip().endswith("{") and not NESTED_DECL_RE.match(stripped):
            lines[i] = set_indent(lines[i], indent)
            close = find_block_end(lines, i, indent)
            normalize_inline_body(lines, i + 1, close, indent)
            i = close + 1
            continue
        if ENUM_KW_RE.match(stripped):
            i = normalize_multiline_type_block(lines, i, indent, end)
            continue
        if is_block_opener(stripped) and NESTED_DECL_RE.match(stripped):
            if stripped.rstrip().endswith("{"):
                close = find_block_end(lines, i, indent)
                normalize_block(lines, i + 1, close - 1, indent)
                fix_member_continuations(lines, i + 1, close - 1, indent)
                i = close + 1
                continue

        i += 1


def fix_member_continuations(lines, start, end, open_indent):
    i = start
    while i <= end:
        stripped = lines[i].lstrip(" ")
        if not stripped or PREPROCESSOR_RE.match(stripped):
            i += 1
            continue
        if CLOSE_BRACE_RE.match(stripped) and line_indent(lines[i]) == open_indent:
            return
        if is_access_line(stripped):
            access_indent = open_indent + 4
            member_indent = access_indent + 4
            i += 1
            prev = ""
            while i <= end:
                s = lines[i].lstrip(" ")
                if not s:
                    prev = ""
                    i += 1
                    continue
                if PREPROCESSOR_RE.match(s):
                    i += 1
                    continue
                ind = line_indent(lines[i])
                if is_access_line(s):
                    break
                if CLOSE_BRACE_RE.match(s) and ind == open_indent:
                    return
                if prev.rstrip().endswith("(") and ind == member_indent:
                    lines[i] = set_indent(lines[i], member_indent + 4)
                elif prev.rstrip().endswith(",") or prev.rstrip().endswith("("):
                    prev_ind = line_indent(lines[i - 1])
                    if ind < prev_ind:
                        lines[i] = set_indent(lines[i], prev_ind)
                elif prev.lstrip().startswith("/**") and s.startswith("*") and not s.startswith("*/"):
                    if ind == member_indent:
                        lines[i] = set_indent(lines[i], member_indent + 1)
                elif prev.lstrip().startswith("*") and s.startswith("*") and not s.startswith("*/"):
                    opener = member_indent
                    if line_indent(lines[i - 1]) == member_indent + 1:
                        lines[i] = set_indent(lines[i], member_indent + 1)
                prev = lines[i]
                i += 1
            continue
        if stripped == "{" or (is_block_opener(stripped) and stripped.rstrip().endswith("{")):
            close = find_block_end(lines, i, line_indent(lines[i]))
            fix_member_continuations(lines, i + 1, close - 1, line_indent(lines[i]))
            i = close + 1
            continue
        i += 1


def process_file(path):
    original = path.read_text(encoding="utf-8")
    trailing_newline = original.endswith("\n")
    content = original[:-1] if trailing_newline else original

    lines = content.split("\n")
    changed = False

    if align_closing_braces(lines):
        changed = True

    i = 0
    while i < len(lines):
        stripped = lines[i].lstrip(" ")
        if not stripped or is_comment_line(stripped) or PREPROCESSOR_RE.match(stripped):
            i += 1
            continue
        if is_block_opener(stripped):
            open_indent = line_indent(lines[i])
            if stripped == "{" or stripped.rstrip().endswith("{"):
                close = find_block_end(lines, i, open_indent)
                before = list(lines)
                normalize_block(lines, i + 1, close - 1, open_indent)
                fix_member_continuations(lines, i + 1, close - 1, open_indent)
                if lines != before:
                    changed = True
                i = close + 1
                continue
        i += 1

    if align_closing_braces(lines):
        changed = True

    new_content = "\n".join(lines)
    if trailing_newline:
        new_content += "\n"

    if new_content != original:
        path.write_text(new_content, encoding="utf-8")
        return True
    return False


def iter_header_files(roots):
    files = []
    seen_inodes = set()
    for root in roots:
        if not root.exists():
            continue
        for path in root.rglob("*"):
            if not path.is_file():
                continue
            if path.suffix not in (".h", ".hpp"):
                continue
            rel = path.as_posix()
            if "/v0." in rel or "/v6." in rel:
                continue
            if "/adapters/" in rel and "/include/" in rel:
                continue
            if "thirdparty" in rel or "tests/fakeit.hpp" in rel:
                continue
            inode = path.stat().st_ino
            if inode in seen_inodes:
                continue
            seen_inodes.add(inode)
            files.append(path)
    return sorted(files)


def main():
    repo = Path(__file__).resolve().parents[1]
    roots = [
        repo / "src" / "core",
        repo / "src" / "middleware",
        repo / "src" / "adapters",
        repo / "include" / "ploutus",
    ]
    changed_files = []
    for path in iter_header_files(roots):
        if process_file(path):
            changed_files.append(path)

    for path in changed_files:
        print(str(path.relative_to(repo)))
    sys.stderr.write("updated %d files\n" % len(changed_files))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
