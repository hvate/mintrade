#!/usr/bin/env python3
"""Normalize PLOUTUS_LOG* messages to the project log convention (docs/LOGGING.md).

Convention: "[module] message key=value key=value"
  - module tag: lowercase snake_case, no "_t" suffix, no colon after "]"
  - optional sub tag: "[module][sub] ..."; optional instance: "[module:instance] ..."
  - fields: key=value, separated by single spaces (no "key: value", "key:value", " / ")
  - no trailing spaces or trailing period

Usage:
  scripts/format-log-messages.py            # dry run: list files that would change
  scripts/format-log-messages.py --diff     # dry run with per-call before/after
  scripts/format-log-messages.py --apply    # rewrite files in place (line endings kept)
  scripts/format-log-messages.py --check    # exit 1 if any call violates the convention

Only string literals of the format argument and log-tag constants are touched,
so format placeholders ({}) and arguments stay exactly the same.
"""

from __future__ import print_function

import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from cpp_format_common import ROOT, iter_cpp_sources  # noqa: E402

# 指向日志标签的变量名：格式串以 "{}" 开头、第一个参数是这些变量时，视为已带标签
TAG_VARS = {"k_log_tag", "tag_", "tag"}

# 文件名过于通用时，模块名用「上级目录_文件名」
GENERIC_STEMS = {"utils", "common", "types", "util", "helpers"}

# 个别文件 / 标签的固定映射
MODULE_BY_PATH = {
    "src/core/exchange/ftdc/td_exchange_imp_t.h": "ftdc_td",
    "src/core/exchange/ftdc/md_exchange_imp_t.h": "ftdc_md",
}
TAG_ALIASES = {
    "wind_td": "batch",       # 早已不存在的 wind 柜台，实为批量下单调试日志
}

SKIP_PREFIXES = ("src/core/log/",)

# 相邻字面量之间允许空白与行尾续行符 "\\"
CALL_RE = re.compile(r'PLOUTUS_LOG[DIWEC]\(\s*((?:"(?:[^"\\\r\n]|\\.)*"(?:\s|\\(?=\r?\n))*)+)(?:,\s*([A-Za-z_]\w*))?')
LITERAL_RE = re.compile(r'"((?:[^"\\\r\n]|\\.)*)"')
LEAD_TAG_RE = re.compile(r'^\[([^\]{}]+)\]\s*:?\s*')
STRATEGY_TAG_RE = re.compile(r'^\[Strategy \{\}\]\s*:?\s*')
FUNC_PREFIX_RE = re.compile(r'^([A-Za-z_]\w*):\s')
KV_RE = re.compile(r'(?<![\w.{}])([A-Za-z_][\w.]*)\s*[:=]\s*(\{[^{}]*\})')
KV_SEP_RE = re.compile(r'(=\{[^{}]*\})\s*[,/;]\s*(?=[A-Za-z_][\w.]*=)')
TAG_CONST_RE = re.compile(r'((?:static\s+)?const\s+char\s*\*\s*(?:const\s+)?)(_LOG|k_log_tag)(\s*=\s*)"([^"]*)"')

LEADING_TAGS_RE = re.compile(r'^(?:\{\}(?:\[[^\]]*\])? |\[[^\]]*\](?:\[[^\]]*\])? )')
ERROR_WORDS = {"failed", "fails", "fail", "exception", "err"}

# 标签后一个空格再接内容；对齐用的十六进制 dump 等允许多个空格
GOOD_TAG_RE = re.compile(r'^\[[a-z0-9_]+(?::[^\]]*)?\](?:\[[a-z0-9_]+\])? +\S')


def snake(name):
    name = name.strip()
    name = re.sub(r'([a-z0-9])([A-Z])', r'\1_\2', name)
    name = re.sub(r'[\s\-]+', '_', name).lower()
    name = re.sub(r'_t$', '', name)
    return TAG_ALIASES.get(name, name)


def module_for(rel, text):
    if rel in MODULE_BY_PATH:
        return MODULE_BY_PATH[rel]
    m = TAG_CONST_RE.search(text)
    if m:
        inner = re.match(r'\[([^\]]+)\]', m.group(4).strip())
        if inner:
            return snake(inner.group(1))
    parts = Path(rel).parts
    if len(parts) > 2 and parts[1] == "adapters":
        return snake(parts[2])
    stem = re.sub(r'_t$', '', Path(rel).stem)
    if parts[1] == "python":
        return "py_" + stem
    if parts[1] == "examples":
        return "demo"
    if stem in GENERIC_STEMS:
        return snake(Path(rel).parent.name) + "_" + stem
    if stem.startswith("regression_t_") or stem == "regression":
        return "regression"
    return snake(stem)


def kv_replace(m):
    key = m.group(1)
    # "query failed: {}" 不是字段名，改成 "query failed error={}"
    if key.lower() in ERROR_WORDS:
        return "%s error=%s" % (key, m.group(2))
    return "%s=%s" % (key, m.group(2))


def normalize_body(pieces, module, tagged_by_var):
    first = pieces[0]
    if tagged_by_var:
        first = re.sub(r'^\{\}\s*:?\s*', '{} ', first)
        # 标签变量后的子标签贴紧：{} [place_order] → {}[place_order]
        sub = re.match(r'^\{\} ?\[([A-Za-z0-9_ ]+)\]\s*:?\s*', first)
        if sub:
            name = snake(sub.group(1))
            rest = first[sub.end():]
            if not rest.strip():
                first = "{} " + name          # 只有子标签、没有内容：子标签本身就是事件名
            else:
                first = ("{} " if name == module else "{}[%s] " % name) + rest
    elif STRATEGY_TAG_RE.match(first):
        first = STRATEGY_TAG_RE.sub('[regression:{}] ', first)
    elif GOOD_TAG_RE.match(first):
        # 已合规；子标签与模块同名时合并：[order_handler][OrderHandler] → [order_handler]
        dup = re.match(r'^\[([a-z0-9_]+)\]\[([a-z0-9_]+)\] ', first)
        if dup and snake(dup.group(2)) == dup.group(1):
            first = "[%s] " % dup.group(1) + first[dup.end():]
    else:
        m = LEAD_TAG_RE.match(first)
        if m:
            name = snake(m.group(1))
            if name.startswith(module + "_"):
                name = name[len(module) + 1:]
            rest = first[m.end():]
            first = ("[%s] " % module if name == module else "[%s][%s] " % (module, name)) + rest
        elif not GOOD_TAG_RE.match(first):
            first = "[%s] " % module + first
    pieces = [first] + pieces[1:]

    out = []
    for index, piece in enumerate(pieces):
        head = ""
        if index == 0:
            lead = LEADING_TAGS_RE.match(piece)
            if lead:
                head, piece = piece[:lead.end()], piece[lead.end():]
        piece = KV_RE.sub(kv_replace, piece)
        piece = KV_SEP_RE.sub(r'\1 ', piece)
        out.append(head + piece)

    last = out[-1].rstrip()
    if last.endswith(".") and not last.endswith("..") and not last.endswith("\\."):
        last = last[:-1]
    out[-1] = last
    return out


def process(rel, text):
    module = module_for(rel, text)
    changes = []

    def fix_const(m):
        value = m.group(4).strip()
        inner = re.match(r'\[([^\]]+)\]', value)
        new_value = "[%s]" % snake(inner.group(1)) if inner else value
        return m.group(1) + "k_log_tag" + m.group(3) + '"%s"' % new_value

    new_text = TAG_CONST_RE.sub(fix_const, text)
    if new_text != text:
        new_text = re.sub(r'\b_LOG\b', 'k_log_tag', new_text)

    def fix_call(m):
        literals = m.group(1)
        pieces = LITERAL_RE.findall(literals)
        tagged = m.group(2) in TAG_VARS and pieces[0].startswith("{}")
        fixed = normalize_body(pieces, module, tagged)
        if fixed == pieces:
            return m.group(0)
        # 原样保留字面量之间的空白（换行 / 缩进）
        seps = re.split(r'"(?:[^"\\\r\n]|\\.)*"', literals)
        rebuilt = seps[0]
        for i, piece in enumerate(fixed):
            rebuilt += '"' + piece + '"' + seps[i + 1]
        changes.append(("".join(pieces), "".join(fixed)))
        start = m.start(1) - m.start(0)
        end = m.end(1) - m.start(0)
        whole = m.group(0)
        return whole[:start] + rebuilt + whole[end:]

    new_text = CALL_RE.sub(fix_call, new_text)
    return module, new_text, changes


def violations(text):
    bad = []
    for m in CALL_RE.finditer(text):
        pieces = LITERAL_RE.findall(m.group(1))
        body = "".join(pieces)
        tagged = m.group(2) in TAG_VARS and re.match(r'^\{\}(?:\[[a-z0-9_]+\])? \S', body) is not None
        if not tagged and not GOOD_TAG_RE.match(body):
            bad.append(("tag", body))
        elif KV_RE.search(LEADING_TAGS_RE.sub("", body).replace("={", "\0")):
            bad.append(("field", body))
        elif body != body.rstrip() or (body.endswith(".") and not body.endswith("..")):
            bad.append(("trailing", body))
    return bad


def main(argv):
    apply = "--apply" in argv
    check = "--check" in argv
    show_diff = "--diff" in argv
    total_files = total_calls = 0
    failed = 0
    for path in iter_cpp_sources(ROOT / "src"):
        rel = path.relative_to(ROOT).as_posix()
        if rel.startswith(SKIP_PREFIXES):
            continue
        raw = path.read_bytes().decode("utf-8")
        if check:
            for kind, body in violations(raw):
                failed += 1
                print("%s: %s: %s" % (rel, kind, body))
            continue
        module, new_text, changes = process(rel, raw)
        if new_text == raw:
            continue
        total_files += 1
        total_calls += len(changes)
        print("%s [%s] %d call(s)" % (rel, module, len(changes)))
        if show_diff:
            for before, after in changes:
                print("    - " + before)
                print("    + " + after)
        if apply:
            path.write_bytes(new_text.encode("utf-8"))
    if check:
        print("%d log call(s) violate docs/LOGGING.md" % failed)
        return 1 if failed else 0
    print("%s %d call(s) in %d file(s)" % ("rewrote" if apply else "would rewrite", total_calls, total_files))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
