#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""一次性迁移：把以前写在仓库里的柜台账号搬进本地账号文件 config/ctp_config.json（权限 600，不进 git）。

账号密码已从仓库删除，但还在 git 历史里。本脚本从历史提交里读出这些账号，按 src/python/scripts/accounts.py
的命名写入本地账号文件，脚本里改成按名字取账号（如 accounts.td("td_ctp")、tool.get_td("CTP") 读 td_CTP）。

用法（在仓库根目录）：
    python scripts/migrate_accounts.py                 # 自动找删除账号文件之前的那次提交
    python scripts/migrate_accounts.py --rev <提交>     # 指定从哪个提交读
    python scripts/migrate_accounts.py --out <路径>     # 写到别处（默认 config/ctp_config.json）

本地账号文件已存在时只补上没有的账号，已有的一律不动。只打印账号名，不打印任何账号字段的值。
迁移完成后请尽快到柜台改密码：旧密码在 git 历史（含已推送的远端）里仍然能看到。
"""
from __future__ import print_function, unicode_literals

import argparse
import io
import json
import os
import re
import stat
import subprocess
import sys
import tempfile

if sys.version_info[0] == 2:
    import codecs
    sys.stdout = codecs.getwriter("utf-8")(sys.stdout)

REPO_ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))

# 示例脚本里按出现顺序的每个 mkt.Md / mkt.Td 调用 → 账号名（与脚本里 accounts.md / accounts.td 用的名字一致）
EXAMPLE_ACCOUNTS = [
    ("src/examples/python/live/test_ctp.py", ["md_ctp", "td_ctp"]),
    ("src/examples/python/live/amqsvr.py", ["md_ctp"]),
    ("src/examples/python/live/zmqsvr.py", ["md_ctp_zmq"]),
    ("src/examples/python/live/get_position_config.py", ["td_ctp"]),
    ("src/examples/python/live/query_contract.py", ["td_ctp"]),
    ("src/examples/python/live/query_position_real.py", ["td_CTPSF"]),
    ("src/examples/python/adapters/cancel_order.py", ["td_ustp"]),
    ("src/examples/python/adapters/ustp.py", ["md_ustp"]),
    ("src/examples/python/adapters/ustp_trade.py", ["md_ustp", "td_ustp"]),
    ("src/examples/python/adapters/xtp.py", ["md_xtp"]),
    ("src/examples/python/adapters/xtp_trade.py", ["md_xtp_trade", "td_xtp"]),
    ("src/examples/python/adapters/rem.py", ["md_rem"]),
    ("src/examples/python/adapters/rem_trade.py", ["md_rem_trade", "td_rem"]),
]
# 旧的 config/ploutus.json 里的账号 → 新账号名
LEGACY_JSON_ACCOUNTS = {"md_ctp": "md_ctp_zmq", "td_ctp1": "td_ctp1"}
IDENTITY = ("ip", "broker", "user", "password")


def git(*args):
    return subprocess.check_output(("git",) + args, cwd=REPO_ROOT).decode("utf-8")


def show(rev, path):
    try:
        return git("show", "%s:%s" % (rev, path))
    except subprocess.CalledProcessError:
        return None


def default_rev():
    # 删除 config/ctp_config.json 的那次提交的上一个提交；还没删（本地尚未拉取）时用 HEAD
    removed = git("log", "-1", "--format=%H", "--diff-filter=D", "--", "config/ctp_config.json").strip()
    return removed + "^" if removed else "HEAD"


def balanced(text, open_index):
    depth = 0
    for i in range(open_index, len(text)):
        if text[i] == "(":
            depth += 1
        elif text[i] == ")":
            depth -= 1
            if depth == 0:
                return text[open_index + 1:i]
    return ""


def strip_comment(line):
    """去掉行尾注释（引号里的 # 不算）。"""
    quote = None
    for i, c in enumerate(line):
        if quote:
            if c == quote:
                quote = None
        elif c in "\"'":
            quote = c
        elif c == "#":
            return line[:i]
    return line


def call_args(body, constants):
    """解析 mkt.Md / mkt.Td 调用的字面参数；跳过注释行。"""
    args = {}
    pattern = re.compile(r"\b(\w+)\s*=\s*(?:\"([^\"]*)\"|'([^']*)'|mkt\.(?:Md|Td)\.(\w+)|([A-Z_][A-Z0-9_]*)\b)")
    for line in body.split("\n"):
        for m in pattern.finditer(strip_comment(line)):
            key = m.group(1)
            if m.group(2) is not None:
                value = m.group(2)
            elif m.group(3) is not None:
                value = m.group(3)
            elif m.group(4) is not None:
                key, value = "type", m.group(4).lower()
            else:
                value = constants.get(m.group(5))
            if value is not None:
                args[key] = value
    return args


def calls(text):
    constants = dict(re.findall(r"(?m)^([A-Z_][A-Z0-9_]*)\s*=\s*\"([^\"]*)\"", text))
    found = []
    for m in re.finditer(r"mkt\.(Md|Td)\(", text):
        found.append((m.group(1).lower(), call_args(balanced(text, m.end() - 1), constants)))
    return found


def tool_accounts(text):
    """tool.py 的 get_td / get_md：每个 name == "X" 分支 → td_X / md_X。"""
    found = []
    for function, kind in (("get_td", "Td"), ("get_md", "Md")):
        start = text.find("def %s(" % function)
        if start < 0:
            continue
        end = text.find("\ndef ", start + 1)
        section = text[start:end if end > 0 else len(text)]
        pattern = r"name\s*==\s*([\"'])([^\"']+)\1\s*:\s*\n\s*return\s+mkt\.%s\(" % kind
        for m in re.finditer(pattern, section):
            body = balanced(section, m.end() - 1)
            found.append(("%s_%s" % (kind.lower(), m.group(2)), call_args(body, {})))
    return found


class Collector(object):
    def __init__(self):
        self.accounts = {}
        self.sources = {}
        self.conflicts = []

    def add(self, name, entry, source):
        entry = dict((k, v) for k, v in entry.items() if v is not None)
        if not entry.get("user") or not entry.get("password"):
            return
        if name not in self.accounts:
            self.accounts[name] = entry
            self.sources[name] = source
            return
        current = self.accounts[name]
        if all(current.get(k) == entry.get(k) for k in IDENTITY):
            for key, value in entry.items():
                current.setdefault(key, value)
        else:
            self.conflicts.append((name, self.sources[name], source))


def collect(rev):
    collector = Collector()
    header = {}

    text = show(rev, "config/ctp_config.json")
    if text:
        root = json.loads(text)
        for key in ("name", "run"):
            if key in root:
                header[key] = root[key]
        for name, entry in (root.get("exchanges") or {}).items():
            collector.add(name, entry, "config/ctp_config.json")

    text = show(rev, "config/ploutus.json")
    if text:
        exchanges = json.loads(text).get("exchanges") or {}
        for old, new in LEGACY_JSON_ACCOUNTS.items():
            if old in exchanges:
                collector.add(new, exchanges[old], "config/ploutus.json")

    for path, names in EXAMPLE_ACCOUNTS:
        text = show(rev, path)
        if not text:
            continue
        found = calls(text)
        if len(found) != len(names):
            print("跳过 %s：找到 %d 个 Md/Td 调用，预期 %d 个" % (path, len(found), len(names)))
            continue
        for (kind, args), name in zip(found, names):
            collector.add(name, args, path)

    text = show(rev, "src/python/scripts/tool.py")
    if text:
        for name, args in tool_accounts(text):
            collector.add(name, args, "src/python/scripts/tool.py")
    return header, collector


def write_private(path, root):
    folder = os.path.dirname(os.path.abspath(path))
    if not os.path.isdir(folder):
        os.makedirs(folder)
    fd, tmp = tempfile.mkstemp(prefix=".accounts.", dir=folder)
    try:
        os.fchmod(fd, stat.S_IRUSR | stat.S_IWUSR)
        text = json.dumps(root, indent=4, sort_keys=True, ensure_ascii=False)
        if not isinstance(text, type("")):
            text = text.decode("utf-8")
        with io.open(fd, "w", encoding="utf-8") as f:
            f.write(text + "\n")
        os.rename(tmp, path)
    except Exception:
        if os.path.exists(tmp):
            os.remove(tmp)
        raise
    os.chmod(path, stat.S_IRUSR | stat.S_IWUSR)


def main():
    parser = argparse.ArgumentParser(description="把旧提交里的柜台账号搬进本地账号文件（权限 600）")
    parser.add_argument("--rev", help="从哪个提交读旧账号（默认：删除 config/ctp_config.json 之前的那次提交）")
    parser.add_argument("--out", default=os.path.join(REPO_ROOT, "config", "ctp_config.json"), help="本地账号文件")
    args = parser.parse_args()

    rev = args.rev or default_rev()
    header, collector = collect(rev)
    if not collector.accounts:
        print("在 %s 里没找到账号，什么都没写" % rev)
        return 1

    root = {"exchanges": {}}
    if os.path.exists(args.out):
        with io.open(args.out, encoding="utf-8") as f:
            root = json.load(f)
        root.setdefault("exchanges", {})
    for key, value in header.items():
        root.setdefault(key, value)

    added, kept = [], []
    for name in sorted(collector.accounts):
        if name in root["exchanges"]:
            kept.append(name)
        else:
            root["exchanges"][name] = collector.accounts[name]
            added.append(name)

    write_private(args.out, root)
    print("从 %s 读出 %d 个账号，写入 %s（权限 600）" % (rev, len(collector.accounts), args.out))
    print("新增 %d 个：%s" % (len(added), ", ".join(added) or "无"))
    if kept:
        print("本地已有、未改动 %d 个：%s" % (len(kept), ", ".join(kept)))
    for name, first, other in collector.conflicts:
        print("注意：%s 在 %s 和 %s 里不一样，用的是前者" % (name, first, other))
    print("旧密码仍在 git 历史里，请尽快到柜台修改密码，再改本地账号文件。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
