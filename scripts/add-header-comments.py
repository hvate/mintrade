#!/usr/bin/env python3
"""Add standard copyright header and class description to C++ headers."""

from __future__ import print_function

import re
import sys
from pathlib import Path

from cpp_format_common import ROOT, should_skip  # noqa: E402

COPYRIGHT_MARK = "2026 Hvate"
STANDARD_COPYRIGHT = ("2026 Hvate", "All rights reserved.")

SKIP_FILES = set()  # handled by cpp_format_common


def should_skip_file(path):
    return should_skip(path)


def has_standard_copyright(text):
    return COPYRIGHT_MARK in text[:800]


def has_description_in_block(block):
    for line in block.splitlines():
        m = re.match(r"\s*\*\s+(\S.+)", line)
        if not m:
            continue
        t = m.group(1).strip()
        if t in STANDARD_COPYRIGHT or t.startswith("/"):
            continue
        if "2026 Hvate" in t:
            continue
        return True
    return False


def extract_comment_blocks(text):
    blocks = []
    for m in re.finditer(r"/\*.*?\*/", text, re.S):
        if m.start() < 2000:
            blocks.append((m.start(), m.end(), m.group(0)))
    return blocks


def parse_desc_from_block(block):
    lines = []
    for line in block.splitlines():
        m = re.match(r"\s*\*\s+(.+)", line)
        if not m:
            continue
        t = m.group(1).strip()
        if not t or t.startswith("/"):
            continue
        if t in STANDARD_COPYRIGHT or "2026 Hvate" in t:
            continue
        if t.startswith("vim:"):
            continue
        lines.append(t)
    return lines


def primary_symbol(content, path):
    for m in re.finditer(
        r"^\s*(?:template\s*<[^>]+>\s*)?(?:class|struct)\s+(\w+)",
        content,
        re.M,
    ):
        name = m.group(1)
        if name not in {"public", "private", "protected"}:
            return name
    stem = path.stem
    if stem.endswith(".hpp"):
        stem = stem[:-4]
    return stem


def vendor_from_path(path):
    parts = path.parts
    if "adapters" in parts:
        i = parts.index("adapters")
        if i + 1 < len(parts):
            return parts[i + 1]
    return ""


def infer_description(name, path):
    rel = str(path.relative_to(ROOT))
    vendor = vendor_from_path(path)

    if rel.startswith("tests/"):
        if "config_fake" in rel:
            return "config_t — 单测用内存 JSON 配置 fixture（init_conf / init_conf_zero_risk）。"
        if "regression_fixture" in rel:
            return "regression_test — 单测共享 regression 构造与 protobuf 填充 helper。"
        if "adapter_mapping_fixture" in rel:
            return "adapter_test — adapter 字段映射单测共享 fixture。"
        if "md_fake" in rel:
            return "md_exchange_t — 单测用 fake 行情 adapter。"
        if "td_fake" in rel:
            return "td_exchange_t — 单测用 fake 交易 adapter。"
        return "{0} — 单测头文件 / helper 声明。".format(name)

    if name == "conf_t":
        return "conf_t — 全局 JSON 配置 registry（add/reset/merge/get by name）。"
    if name == "trade_server_t":
        return (
            "trade_server_t — 策略与 Td 之间的交易服务（Ts）：报单/撤单/回报路由与 local_id 映射。"
        )
    if "md_exchange" in name:
        prefix = (vendor + " ") if vendor else ""
        return "{0} — {1}行情 adapter，订阅/接收 tick 并发布 market_data。".format(name, prefix)
    if "td_exchange" in name:
        prefix = (vendor + " ") if vendor else ""
        return "{0} — {1}交易 adapter，报单/撤单/查询转发至柜台。".format(name, prefix)
    if name.endswith("_i"):
        return "{0} — 抽象接口定义。".format(name)
    if name.endswith("_parser_t"):
        return "{0} — 解析相关配置/输入文本。".format(name)
    if "mapping" in rel or "Mapping" in name:
        return "{0} — 柜台字段与 protobuf 之间的映射（可单测，无需链 vendor SDK）。".format(name)
    if name == "strcpy_s":
        return "strcpy_s — 平台字符串拷贝函数指针（运行时注入）。"
    if "fixture" in rel or "Fixture" in name:
        return "{0} — 测试/示例共享 fixture。".format(name)
    if rel.startswith("src/examples/"):
        return "{0} — C++ demo 共享 helper / 配置。".format(name)
    if rel.startswith("src/middleware/"):
        return "{0} — middleware 组件接口与工具。".format(name)
    if name.endswith("_t"):
        return "{0} — 本模块核心类型声明。".format(name)
    return "{0} — 本头文件类型与接口声明。".format(name)


def build_header(desc_lines):
    out = ["/*", " * 2026 Hvate", " * All rights reserved.", " *"]
    for line in desc_lines:
        out.append(" * " + line.rstrip())
    out.append(" */")
    return "\n".join(out) + "\n"


def strip_leading_comments_and_vim(text):
    rest = text.lstrip("\ufeff")
    while True:
        if rest.startswith("#pragma once"):
            idx = rest.find("\n")
            pragma = rest[: idx + 1] if idx >= 0 else rest
            rest = rest[idx + 1 :] if idx >= 0 else ""
            return pragma, rest.lstrip("\n")
        m = re.match(r"/\*.*?\*/\s*", rest, re.S)
        if m:
            rest = rest[m.end() :]
            continue
        break
    return "", rest


def process_file(path):
    text = path.read_text(encoding="utf-8", errors="replace")
    if has_standard_copyright(text):
        blocks = extract_comment_blocks(text)
        if blocks and has_description_in_block(blocks[0][2]):
            if "All rights reserved" in text[:800]:
                return None
        first_block = blocks[0][2] if blocks else ""
        desc = parse_desc_from_block(first_block)
        if not desc:
            desc = [infer_description(primary_symbol(text, path), path)]
        new_header = build_header(desc)
        if blocks:
            start, end, _ = blocks[0]
            body = text[:start] + new_header + text[end:].lstrip("\n")
            body = re.sub(r"(\*/)\n\n+", r"\1\n", body, count=1)
        else:
            body = new_header + text
        if body != text:
            return body
        return None

    pragma, rest = strip_leading_comments_and_vim(text)

    desc_lines = []
    blocks = extract_comment_blocks(rest)
    if blocks and blocks[0][0] < 300:
        desc_lines = parse_desc_from_block(blocks[0][2])
        rest = rest[: blocks[0][0]] + rest[blocks[0][1] :]
        rest = rest.lstrip("\n")

    inline_after_guard = re.match(
        r"(#ifndef[^\n]+\n#define[^\n]+\n)(/\*.*?\*/\n+)?",
        rest,
        re.S,
    )
    if inline_after_guard and inline_after_guard.group(2):
        desc_lines = parse_desc_from_block(inline_after_guard.group(2)) or desc_lines
        rest = inline_after_guard.group(1) + rest[inline_after_guard.end() :]

    if not desc_lines:
        desc_lines = [infer_description(primary_symbol(text, path), path)]

    header = build_header(desc_lines)
    if pragma:
        return pragma + header + rest
    return header + rest


def main():
    changed = []
    for base in (ROOT / "src", ROOT / "tests"):
        if not base.is_dir():
            continue
        for path in sorted(base.rglob("*")):
            if path.suffix not in {".h", ".hpp"}:
                continue
            if should_skip_file(path):
                continue
            new = process_file(path)
            if new is not None and new != path.read_text(encoding="utf-8", errors="replace"):
                path.write_text(new, encoding="utf-8")
                changed.append(str(path.relative_to(ROOT)))
    print("updated {} files".format(len(changed)))
    for rel in changed:
        print(" ", rel)
    return 0


if __name__ == "__main__":
    sys.exit(main())
