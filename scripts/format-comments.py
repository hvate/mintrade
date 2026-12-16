#!/usr/bin/env python3
"""Unify function / type comments (docs/CPP_STYLE.md「注释」).

    头文件（.h / .hpp）
      · 声明层（命名空间 / 类里）函数和类型上方的注释一律用块注释：
        src/core 下用 /* ... */，其余目录用 /** ... */（下称「声明注释」）：
          // 说明                      /* 说明 */
          void f();          ->        void f();
        另一种块注释记号（/** */ 或 /* */）也改成本目录的写法；分节标记（// ---- xxx ----）保持 //。
      · 函数体里的 /** */、/* */ 改成 //。
    实现文件（.cpp）
      · 除文件头版权块外，独占行的 /** */、/* */ 一律改成 //。
    声明注释统一排版：首尾各占一行，中间每行 " * " 开头，收尾 */ 与 * 对齐；
    只有一行内容且不超过 MAX_COLUMNS 的写成单行。

Lines inside string / raw-string literals and preprocessor directives are left alone.
Line endings (CRLF) are preserved. `--check` only reports. See docs/CPP_STYLE.md.
"""

from __future__ import print_function

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))

from cpp_format_common import iter_cpp_sources  # noqa: E402

MAX_COLUMNS = 160
# 这些目录下的声明注释用 /* */，其余用 /** */
PLAIN_DOC_DIRS = (Path(__file__).resolve().parents[1] / "src" / "core",)
# 分节标记：只有符号的横线 / 等号，或「---- 标题 ----」「—— 标题 ——」
SECTION = re.compile(r"^\s*(-{3,}|={3,}|\*{3,}|[—─]{2,})|(-{3,}|={3,}|[—─]{2,})\s*$")
# 注释掉的代码、待办、「以下…」分组说明：这类 // 不当函数说明
NOT_DOC = re.compile(r"^(TODO|FIXME|XXX|NOLINT|clang-format|namespace\b|以下|下面|以上)|[;{}]\s*$")
KEYWORD_CALLS = {"if", "for", "while", "switch", "sizeof", "decltype", "alignas", "alignof", "static_assert",
                 "return", "catch", "noexcept", "requires", "defined"}
RAW_START = re.compile(r'R"([^ ()\\\t\r\n]{0,16})\(')


def _split_eol(line):
    if line.endswith("\r\n"):
        return line[:-2], "\r\n"
    if line.endswith("\n"):
        return line[:-1], "\n"
    return line, ""


class LineInfo(object):
    __slots__ = ("state", "code_scope")

    def __init__(self, state, code_scope):
        self.state = state            # 行首状态：normal / block / raw / pp
        self.code_scope = code_scope  # 行首是否在函数体（或初始化器）里


def _classify_brace(head, in_code):
    """`{` 打开的是声明层（命名空间 / 类 / 枚举 / extern "C"）还是代码层。"""
    if in_code:
        return True
    h = re.sub(r"^\s*template\s*<.*?>\s*", "", head.strip())
    if re.match(r"^(typedef\s+)?(class|struct|union|enum)\b", h):
        return False
    if re.match(r"^(inline\s+)?namespace\b", h) or re.match(r'^extern\s+"C(\+\+)?"', h):
        return False
    return True


def scan(bodies):
    """逐行给出行首的词法状态与作用域。"""
    infos = []
    stack = []        # True = 代码层
    head = []         # 当前语句开头到现在的文本（去掉字面量）
    state = "normal"
    raw_delim = None
    for line in bodies:
        infos.append(LineInfo(state, bool(stack) and stack[-1]))
        if state == "pp" or (state == "normal" and line.lstrip().startswith("#")):
            state = "pp" if line.rstrip().endswith("\\") else "normal"
            continue
        i, n = 0, len(line)
        while i < n:
            if state == "block":
                j = line.find("*/", i)
                if j < 0:
                    i = n
                    break
                state, i = "normal", j + 2
                continue
            if state == "raw":
                end = ")" + raw_delim + '"'
                j = line.find(end, i)
                if j < 0:
                    i = n
                    break
                state, i = "normal", j + len(end)
                head.append('""')
                continue
            c = line[i]
            if line.startswith("//", i):
                break
            if line.startswith("/*", i):
                state, i = "block", i + 2
                continue
            m = RAW_START.match(line, i)
            if m and (i == 0 or not (line[i - 1].isalnum() or line[i - 1] == "_") or line[i - 1] in "uU8L"):
                raw_delim = m.group(1)
                state, i = "raw", m.end()
                continue
            if c in "\"'":
                q, i = c, i + 1
                while i < n:
                    if line[i] == "\\":
                        i += 2
                        continue
                    if line[i] == q:
                        i += 1
                        break
                    i += 1
                head.append('""')
                continue
            if c == "{":
                stack.append(_classify_brace("".join(head), bool(stack) and stack[-1]))
                head = []
            elif c == "}":
                if stack:
                    stack.pop()
                head = []
            elif c == ";":
                head = []
            else:
                head.append(c)
            i += 1
        head.append(" ")
    return infos


def _statement_after(bodies, infos, idx):
    """从 idx 起取一条声明（到声明层的 `;` 或 `{` 为止），返回 (文本, 结束符)。"""
    text = []
    depth = 0
    for k in range(idx, min(idx + 12, len(bodies))):
        if infos[k].state != "normal":
            return None, None
        line = re.sub(r"//.*$", "", bodies[k])
        s = line.strip()
        if not text and (re.match(r"^template\s*<.*>$", s) or re.match(r"^\[\[.*\]\]$", s)):
            continue
        for c in line:
            if c == "(":
                depth += 1
            elif c == ")":
                depth -= 1
            elif depth == 0 and c in ";{":
                text.append(line[:line.index(c)])
                return " ".join(t.strip() for t in text), c
        text.append(line)
    return None, None


def _first_call_paren(text):
    """第一个不在模板实参里的 `(` 的位置。"""
    angle = 0
    for i, c in enumerate(text):
        if c == "<":
            angle += 1
        elif c == ">" and angle:
            angle -= 1
        elif c == "(" and angle == 0:
            return i
    return -1


def decl_kind(bodies, infos, idx):
    """声明层 idx 行开始的是函数（'func'）、类型定义（'type'）还是别的（None）。"""
    text, end = _statement_after(bodies, infos, idx)
    if text is None:
        return None
    t = re.sub(r"^\s*template\s*<.*?>\s*", "", text).strip()
    t = re.sub(r"^\[\[.*?\]\]\s*", "", t)
    if re.match(r"^(typedef\s+)?(class|struct|union|enum)\b", t):
        return "type" if end == "{" else None
    if re.match(r"^(using|typedef|friend\s+(class|struct)|return|public|private|protected|case|default)\b", t):
        return None
    pos = _first_call_paren(t)
    if pos < 0:
        return None
    pre = t[:pos].rstrip()
    if "=" in pre and "operator" not in pre:
        return None
    m = re.search(r"(operator\s*\S+|~?[A-Za-z_]\w*)$", pre)
    if not m:
        return None
    name = m.group(1)
    if name in KEYWORD_CALLS or re.fullmatch(r"[A-Z][A-Z0-9_]*", name):
        return None
    return "func"


def _block_lines(bodies, start):
    """独占行的 /* */ 块：返回结束行号；块后同一行还有代码、或块在行中间开始时返回 -1。"""
    first = bodies[start].strip()
    if not first.startswith("/*"):
        return -1
    if "*/" in first[2:]:
        return start if first.endswith("*/") and first.find("*/", 2) == len(first) - 2 else -1
    for k in range(start + 1, len(bodies)):
        if "*/" in bodies[k]:
            s = bodies[k].strip()
            return k if s.endswith("*/") and s.find("*/") == len(s) - 2 else -1
    return -1


def _block_text(bodies, start, end):
    """块注释的内容行（去掉 /** / * / */ 记号，保留内容里的相对缩进），首尾空行去掉。"""
    out = []
    first_on_open = bool(re.sub(r"^/\*+!?", "", bodies[start].strip()).rstrip("*/ ").strip())
    for k in range(start, end + 1):
        s = bodies[k].strip()
        if k == start:
            s = re.sub(r"^/\*+!?", "", s)
        if k == end:
            s = re.sub(r"\*+/$", "", s)
        if k != start:
            m = re.match(r"^\*(?!/)\s?(.*)$", s)
            if m:
                s = m.group(1)
        out.append(s.rstrip())
    while out and not out[0].strip():
        out.pop(0)
    while out and not out[-1].strip():
        out.pop()
    # 文字从 /** 同一行开始时，续行多出来的空格是为了和它对齐；否则缩进是内容本身（列表等）
    return _dedent(out) if first_on_open else out


def _dedent(text):
    """首行顶格；其余行去掉公共缩进（续行为了和首行文字对齐多出来的空格），保留列表等相对缩进。"""
    if not text:
        return text
    rest = [t for t in text[1:] if t.strip()]
    common = min((len(t) - len(t.lstrip()) for t in rest), default=0)
    return [text[0].strip()] + [t[common:] if t.strip() else "" for t in text[1:]]


def _slash_lines(indent, text):
    return [indent + ("// " + t if t.strip() else "//") for t in text]


def doc_opener(path):
    """声明注释的起始记号：PLAIN_DOC_DIRS 下是 /*，其余是 /**。"""
    full = Path(path).resolve()
    return "/*" if any(d == full or d in full.parents for d in PLAIN_DOC_DIRS) else "/**"


def _doc_lines(indent, text, opener):
    if len(text) == 1 and len(indent) + len(opener) + len(text[0]) + 4 <= MAX_COLUMNS and not text[0].startswith("@"):
        return [indent + opener + " " + text[0].strip() + " */"]
    out = [indent + opener]
    out.extend(indent + (" * " + t if t.strip() else " *") for t in text)
    out.append(indent + " */")
    return out


def _is_section(text):
    return len(text) == 1 and bool(SECTION.search(text[0]))


def transform(text, is_header, opener="/**"):
    """Return (new_text, count)；opener 是声明注释的起始记号（见 doc_opener）。"""
    parts = [_split_eol(line) for line in text.splitlines(True)]
    bodies = [p[0] for p in parts]
    infos = scan(bodies)
    first_nonblank = next((i for i, b in enumerate(bodies) if b.strip()), 0)
    out = []
    count = 0
    i = 0
    n = len(bodies)
    while i < n:
        body, eol = parts[i]
        info = infos[i]
        s = body.strip()
        indent = body[:len(body) - len(body.lstrip())]
        if info.state != "normal":
            out.append(body + eol)
            i += 1
            continue

        # 文件头块原样保留
        end = _block_lines(bodies, i) if s.startswith("/*") else -1
        if end >= 0 and i == first_nonblank:
            out.extend(parts[k][0] + parts[k][1] for k in range(i, end + 1))
            i = end + 1
            continue

        if end >= 0:
            content = _block_text(bodies, i, end)
            nxt = end + 1
            want_doc = (is_header and not info.code_scope and not _is_section(content)
                        and nxt < n and bodies[nxt].strip() and decl_kind(bodies, infos, nxt) is not None)
            if not content:
                new = []
            elif want_doc:
                new = _doc_lines(indent, content, opener)
            elif is_header and not info.code_scope and s.startswith(opener) and not _is_section(content):
                # 头文件声明层的其他声明注释（成员变量、分组说明等）：只统一排版
                new = _doc_lines(indent, content, opener)
            else:
                new = _slash_lines(indent, content)
            old = bodies[i:end + 1]
            if new != old:
                count += 1
            eol_out = parts[end][1] or eol
            out.extend(x + eol_out for x in new)
            i = end + 1
            continue

        # 头文件声明层：紧贴在函数 / 类型上方的一段 // 改成声明注释
        if is_header and not info.code_scope and s.startswith("//") and not s.startswith("///"):
            j = i
            run = []
            while j < n and infos[j].state == "normal" and bodies[j].strip().startswith("//") \
                    and bodies[j][:len(indent)] == indent and bodies[j][len(indent):len(indent) + 2] == "//":
                run.append(re.sub(r"^//+ ?", "", bodies[j].strip()).rstrip())
                j += 1
            # 开头的分节标记（及其后的空 //）原样保留，只看紧贴声明的那段说明
            lead = 0
            while lead < len(run) and (_is_section([run[lead]]) or not run[lead].strip()):
                lead += 1
            doc = run[lead:]
            while doc and not doc[-1].strip():
                doc.pop()
            is_doc = (j < n and bodies[j].strip() and not bodies[j].strip().startswith(("//", "/*", "#"))
                      and bodies[j][:len(indent)] == indent and not bodies[j][len(indent):len(indent) + 1].isspace()
                      and doc and len(doc) == len(run) - lead
                      and not any(_is_section([t]) or NOT_DOC.search(t.strip()) for t in doc if t.strip())
                      and decl_kind(bodies, infos, j) is not None)
            if is_doc:
                out.extend(parts[k][0] + parts[k][1] for k in range(i, i + lead))
                eol_out = parts[j - 1][1] or eol
                out.extend(x + eol_out for x in _doc_lines(indent, doc, opener))
                count += 1
                i = j
                continue
            out.extend(parts[k][0] + parts[k][1] for k in range(i, j))
            i = j
            continue

        out.append(body + eol)
        i += 1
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
        new_text, count = transform(text, path.suffix in (".h", ".hpp"), doc_opener(path))
        if new_text == text:
            continue
        total += count
        if check:
            print("{}: {} comment(s) not in project style".format(path, count))
        else:
            path.write_bytes(new_text.encode("utf-8"))
    print("format-comments: {} comment(s) {}".format(total, "found" if check else "rewritten"))
    return 1 if (check and total) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
