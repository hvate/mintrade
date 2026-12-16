#!/usr/bin/env python3
"""Audit C++ files against project formatting rules (vendor SDK excluded)."""

from __future__ import print_function

import re
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

from cpp_format_common import iter_cpp_sources  # noqa: E402

IF_START = re.compile(r"^(\s*)if\s*\(")
ELSE = re.compile(r"^\s*else\b")
CLOSE_BRACE = re.compile(r"^\s*\}\s*$")
ACCESS = re.compile(r"^(public|private|protected)\s*:\s*$")
CLASS_HEAD = re.compile(r"^\s*(class|struct)\s+")
COPYRIGHT_MARK = "2026 Hvate"
RIGHTS_MARK = "All rights reserved"
INIT_CONF = re.compile(r"^\s*(config_t::init_conf|init_conf_zero_risk)\(\);\s*$")


def line_indent(line):
    return len(line) - len(line.lstrip(" \t"))


def has_blank_between(lines, a, b):
    for k in range(a + 1, b):
        if not lines[k].strip():
            return True
    return False


def find_open_brace(lines, start):
    i = start
    while i < len(lines):
        if "{" in lines[i]:
            return i
        if ";" in lines[i] and "{" not in lines[i]:
            return None
        i += 1
    return None


def parse_first_comment_block(text):
    m = re.match(r"/\*.*?\*/", text, re.S)
    return m.group(0) if m else ""


def has_description_in_block(block):
    for line in block.splitlines():
        m = re.match(r"\s*\*\s+(\S.+)", line)
        if not m:
            continue
        t = m.group(1).strip()
        if t in ("2026 Hvate", "All rights reserved.") or t.startswith("/"):
            continue
        if "2026 Hvate" in t:
            continue
        return True
    return False


def check_header_file(text, path):
    issues = []
    if path.suffix not in {".h", ".hpp"}:
        return issues
    head = text[:1200]
    if COPYRIGHT_MARK not in head:
        issues.append((1, "header missing copyright block (2026 Hvate)"))
        return issues
    if RIGHTS_MARK not in head:
        issues.append((1, "header missing `All rights reserved.`"))
    block = parse_first_comment_block(text)
    if block and not has_description_in_block(block):
        issues.append((1, "header missing class/file description after copyright"))
    m = re.match(r"/\*.*?\*/\n\n(\s*(?:#ifndef|#pragma\s+once))", text, re.S)
    if m and COPYRIGHT_MARK in text[:800]:
        issues.append((1, "blank line after copyright header `*/` (should be none)"))
    return issues


def check_anon_ns_indent(lines):
    hits = []
    for i, line in enumerate(lines):
        if re.match(r"^namespace\s*$", line) and i + 1 < len(lines):
            if lines[i + 1].strip() != "{":
                continue
            if i + 2 < len(lines) and lines[i + 2].strip():
                body = lines[i + 2]
                if body.startswith(("class ", "struct ", "void ", "static ")):
                    hits.append((i + 3, "anonymous namespace body not indented (expected 4 spaces)"))
    return hits


def check_ns_blank_after_brace(lines):
    """`{` 后不应有空行（与 tests-cpp-style / src-cpp-style 一致）。"""
    hits = []
    for i, line in enumerate(lines):
        is_ns = re.match(r"^(namespace|\s+namespace)\s+\w+\s*$", line) or line.strip() == "namespace"
        if not is_ns:
            continue
        j = i + 1
        while j < len(lines) and not lines[j].strip():
            j += 1
        if j < len(lines) and lines[j].strip() == "{":
            k = j + 1
            if k < len(lines) and not lines[k].strip():
                hits.append((k + 1, "unexpected blank line after namespace `{`"))
    return hits


def check_access_indent(lines):
    hits = []
    i = 0
    while i < len(lines):
        if CLASS_HEAD.match(lines[i]):
            ob = find_open_brace(lines, i)
            if ob is None:
                i += 1
                continue
            base = line_indent(lines[ob])
            cb = ob + 1
            depth = 0
            while cb < len(lines):
                depth += lines[cb].count("{")
                depth -= lines[cb].count("}")
                if depth < 0:
                    break
                body = lines[cb].strip()
                ind = line_indent(lines[cb])
                if depth == 0 and body.startswith("}"):
                    break
                if depth == 1 and ACCESS.match(body) and ind == base:
                    hits.append((cb + 1, "`public:`/`private:` same indent as class `{`"))
                cb += 1
            i = cb + 1
            continue
        i += 1
    return hits


def check_bad_inherit(line):
    compact = line.replace(" ", "")
    if re.search(r"(class|struct)\S+[^:]:(?:public|private|protected)\b", compact):
        return True
    if re.search(r"(class|struct)\s+\S+\s*:(?:public|private|protected)\b", line):
        return True
    return False


INIT_COLON = re.compile(r"^(\s+):(?!\s*(?:public|private|protected)\b)(.*)$")
INHERIT_COLON = re.compile(r"^\s+:\s*(?:public|private|protected)\b")
INIT_ITEM = re.compile(
    r"^\s+(?:this->)?[~]?[A-Za-z_][\w:]*(?:\s*<[^;{()]*>)?\s*[({]"
)


def _paren_brace_balance(s):
    bal = 0
    for ch in s:
        if ch in "({":
            bal += 1
        elif ch in ")}":
            bal -= 1
    return bal


def check_ctor_init_colon(lines):
    """Ctor init-list `:` at declarator+2; continuations at colon_indent+2."""
    hits = []
    i = 0
    while i < len(lines):
        line = lines[i]
        if INHERIT_COLON.match(line):
            i += 1
            continue
        m = INIT_COLON.match(line.rstrip("\n\r"))
        if not m:
            i += 1
            continue
        j = i - 1
        while j >= 0 and not lines[j].strip():
            j -= 1
        if j < 0 or not lines[j].rstrip().endswith(")"):
            i += 1
            continue
        want_colon = line_indent(lines[j]) + 2
        got_colon = line_indent(line)
        if got_colon != want_colon:
            hits.append(
                (
                    i + 1,
                    "ctor init-list `:` indent should be declarator+2 (got {}, want {})".format(
                        got_colon, want_colon
                    ),
                )
            )
        # Continuations aligned with first token after `: ` → colon_indent + 2
        want_cont = got_colon + 2
        balance = _paren_brace_balance(m.group(2))
        k = i + 1
        while k < len(lines):
            cont = lines[k]
            stripped = cont.strip()
            if not stripped:
                break
            if stripped.startswith("{"):
                break
            if balance > 0:
                balance += _paren_brace_balance(stripped)
                k += 1
                continue
            if not INIT_ITEM.match(cont):
                break
            got_cont = line_indent(cont)
            if got_cont != want_cont:
                hits.append(
                    (
                        k + 1,
                        "ctor init-list continuation indent should be colon+2 "
                        "(got {}, want {})".format(got_cont, want_cont),
                    )
                )
            balance += _paren_brace_balance(stripped)
            k += 1
            if not stripped.endswith(","):
                break
        i = k if k > i + 1 else i + 1
    return hits


def check_init_conf_blank(lines):
    hits = []
    in_test = False
    depth = 0
    for i, line in enumerate(lines):
        if line.strip().startswith("TEST_CASE"):
            in_test = True
            depth = 0
        if not in_test:
            continue
        depth += line.count("{") - line.count("}")
        if INIT_CONF.match(line) and i + 1 < len(lines) and not lines[i + 1].strip():
            hits.append((i + 2, "blank line after init_conf() in TEST_CASE"))
        if depth <= 0 and not line.strip().startswith("TEST_CASE") and i > 0:
            if line.strip() == "}":
                in_test = False
    return hits


def check_sibling_if(lines):
    hits = []
    for i, line in enumerate(lines):
        if CLOSE_BRACE.match(line):
            j = i + 1
            while j < len(lines) and not lines[j].strip():
                j += 1
            if j < len(lines) and not ELSE.match(lines[j]):
                m = IF_START.match(lines[j])
                if m and line_indent(lines[j]) == line_indent(line) and not has_blank_between(lines, i, j):
                    hits.append((j + 1, "missing blank line between consecutive if blocks"))
            continue
        m = IF_START.match(line)
        if not m or "{" in line:
            continue
        ind = len(m.group(1))
        if ";" in line:
            j = i + 1
            while j < len(lines) and not lines[j].strip():
                j += 1
            if (
                j < len(lines)
                and IF_START.match(lines[j])
                and line_indent(lines[j]) == ind
                and not ELSE.match(lines[j])
                and not has_blank_between(lines, i, j)
            ):
                hits.append((j + 1, "missing blank line between consecutive if statements"))
    return hits


CLASS_HEAD = re.compile(r"^\s*(class|struct)\s+")


def check_class_brace_indent(lines):
    hits = []
    i = 0
    while i < len(lines):
        line = lines[i]
        if not CLASS_HEAD.match(line) or "{" in line.rstrip():
            i += 1
            continue
        j = i + 1
        while j < len(lines) and not lines[j].strip():
            j += 1
        if j < len(lines) and lines[j].strip() == "{":
            ci = line_indent(line)
            bi = line_indent(lines[j])
            if ci != bi:
                hits.append((i + 1, "class/struct line indent ({0}) != following `{{` ({1})".format(ci, bi)))
        i += 1
    return hits


_PTR_REF_FMT = None


def _ptr_ref_formatter():
    global _PTR_REF_FMT
    if _PTR_REF_FMT is None:
        import importlib.util

        spec = importlib.util.spec_from_file_location(
            "format_ptr_ref_attach",
            Path(__file__).resolve().parent / "format-ptr-ref-attach.py",
        )
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        _PTR_REF_FMT = mod
    return _PTR_REF_FMT


def check_ptr_ref_attach(lines):
    """`Type&` / `Type*` attach to the type (see format-ptr-ref-attach.py)."""
    mod = _ptr_ref_formatter()
    hits = []
    in_block = False
    for i, line in enumerate(lines):
        if in_block:
            if "*/" in line:
                in_block = False
            continue
        stripped = line.lstrip()
        if stripped.startswith("/*") and "*/" not in line:
            in_block = True
            continue
        if mod.fix_line(line) != line:
            hits.append(
                (
                    i + 1,
                    "`&`/`*` should attach to the type (`msg_t& msg`, `msg_t* ptr`)",
                )
            )
    return hits


_IF_SINGLE_FMT = None


def _if_single_formatter():
    global _IF_SINGLE_FMT
    if _IF_SINGLE_FMT is None:
        import importlib.util

        spec = importlib.util.spec_from_file_location(
            "format_if_single_line",
            Path(__file__).resolve().parent / "format-if-single-line.py",
        )
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        _IF_SINGLE_FMT = mod
    return _IF_SINGLE_FMT


def check_single_statement_if(lines):
    """块里只有一条单行语句的 if 写成一行（see format-if-single-line.py）。"""
    return [
        (i + 1, "`if` with a single one-line statement should be one line (`if (cond) stmt;`)")
        for i, _ in _if_single_formatter().find_single_statement_ifs(lines)
    ]


_COMMENTS_FMT = None


def _comments_formatter():
    global _COMMENTS_FMT
    if _COMMENTS_FMT is None:
        import importlib.util

        spec = importlib.util.spec_from_file_location(
            "format_comments",
            Path(__file__).resolve().parent / "format-comments.py",
        )
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        _COMMENTS_FMT = mod
    return _COMMENTS_FMT


def check_comments(path, text):
    """函数 / 类型注释：头文件块注释（src/core 用 /* */，其余 /** */）、.cpp //、块排版对齐（see format-comments.py）。"""
    fmt = _comments_formatter()
    new_text, _ = fmt.transform(text, path.suffix in (".h", ".hpp"), fmt.doc_opener(path))
    if new_text == text:
        return []
    old_lines = text.splitlines()
    new_lines = new_text.splitlines()
    for i, (a, b) in enumerate(zip(old_lines, new_lines)):
        if a != b:
            return [(i + 1, "comment not in project style (run scripts/format-comments.py)")]
    return [(min(len(old_lines), len(new_lines)) + 1, "comment not in project style (run scripts/format-comments.py)")]


def audit_file(path):
    text = path.read_text(encoding="utf-8", errors="replace")
    lines = text.splitlines()
    issues = []

    issues.extend(check_header_file(text, path))
    issues.extend(check_class_brace_indent(lines))
    issues.extend(check_anon_ns_indent(lines))
    issues.extend(check_ns_blank_after_brace(lines))

    for i, line in enumerate(lines):
        if check_bad_inherit(line):
            issues.append((i + 1, "inheritance missing space before colon (` : public`)"))

    issues.extend(check_ctor_init_colon(lines))
    issues.extend(check_access_indent(lines))

    if str(path).startswith(str(ROOT / "tests")):
        issues.extend(check_init_conf_blank(lines))
        for i, line in enumerate(lines):
            if line.strip() == "} // namespace":
                continue
            if re.match(r"^\s*\}\s*$", line) and i + 1 < len(lines) and lines[i + 1].strip().startswith("TEST_CASE"):
                issues.append((i + 1, "use `} // namespace` before TEST_CASE"))

    issues.extend(check_sibling_if(lines))
    issues.extend(check_single_statement_if(lines))
    issues.extend(check_ptr_ref_attach(lines))
    issues.extend(check_comments(path, text))
    return issues


def run_audit():
    file_issues = {}
    by_rule = defaultdict(list)
    for path in iter_cpp_sources():
        rel = str(path.relative_to(ROOT))
        issues = audit_file(path)
        if issues:
            file_issues[rel] = issues
            for ln, msg in issues:
                by_rule[msg].append((rel, ln))
    return file_issues, by_rule


def main():
    file_issues, by_rule = run_audit()

    print("=== Format audit (vendor SDK excluded) ===")
    print("files with issues: {}".format(len(file_issues)))
    print()
    for msg, items in sorted(by_rule.items(), key=lambda x: -len(x[1])):
        print("[{}] {} ({} hits)".format(len(items), msg, len(items)))
        for rel, ln in items[:8]:
            print("  {}:{}".format(rel, ln))
        if len(items) > 8:
            print("  ... and {} more".format(len(items) - 8))
        print()

    if file_issues:
        print("=== All affected files ===")
        for rel in sorted(file_issues):
            print("{} ({} issues)".format(rel, len(file_issues[rel])))
    return 1 if file_issues else 0


if __name__ == "__main__":
    sys.exit(main())
