#!/usr/bin/env python2
# -*- coding: utf-8 -*-
"""
列出并校验 signals.conf 与 symbol_list.conf 的对应关系。

不启动 Signal Server；用于在改 conf 或接入 Ss 前检查 port/dep 是否能在 symbol 段解析到合约。
详见 src/core/signal/README.md §4。
"""

from __future__ import print_function
import os
import sys
import json

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import ploutus_env

ploutus_env.setup()

# signals.conf 中 signal_parser 实际读取的字段（type 等文档字段不校验）
_REQUIRED = ("port", "var")
_OPTIONAL = ("len", "calc", "pwr", "mode", "field", "dep", "beta", "std", "name")
_SUPPORTED_VAR = frozenset(
    ("bv", "rel", "return", "tv", "vi", "wd", "dv", "ov", "do", "ts", "bd", "bo")
)

def _load_json(path):
    with open(path, "rb") as f:
        return json.load(f)

def _symbol_ports(symbol_conf):
    """symbol_list.conf 顶层键为 port（如 rb）。"""
    if not isinstance(symbol_conf, dict):
        return set()
    return set(symbol_conf.keys())

def _contract_for_port(symbol_conf, port):
    entry = symbol_conf.get(port)
    if not entry or not isinstance(entry, dict):
        return None
    return entry.get("contract")

def check():
    signal_path = ploutus_env.config_path("signals.conf")
    symbol_path = ploutus_env.config_path("symbol_list.conf")

    print("signals.conf :", signal_path)
    print("symbol_list  :", symbol_path)

    if not os.path.isfile(signal_path):
        print("ERROR: missing signals.conf", file=sys.stderr)
        sys.exit(1)
    if not os.path.isfile(symbol_path):
        print("ERROR: missing symbol_list.conf", file=sys.stderr)
        sys.exit(1)

    signals = _load_json(signal_path)
    symbols = _load_json(symbol_path)
    ports = _symbol_ports(symbols)

    print("ports :", ports)

    if not isinstance(signals, dict):
        print("ERROR: signals.conf must be a JSON object", file=sys.stderr)
        sys.exit(1)

    ok = 0
    bad = 0
    for key in sorted(signals.keys()):
        spec = signals[key]
        if not isinstance(spec, dict):
            print("[INVALID] %s — entry is not an object" % key)
            bad += 1
            continue

        missing = [f for f in _REQUIRED if f not in spec]
        if missing:
            print("[INVALID] %s — missing fields: %s" % (key, ", ".join(missing)))
            bad += 1
            continue

        var = spec.get("var", "")
        port = spec.get("port", "")
        dep = spec.get("dep")
        problems = []

        if var not in _SUPPORTED_VAR:
            problems.append("unknown var=%r" % var)
        if port not in ports:
            problems.append("port %r not in symbol_list.conf" % port)
        elif not _contract_for_port(symbols, port):
            problems.append("port %r has no contract" % port)
        if dep and dep not in ports:
            problems.append("dep %r not in symbol_list.conf" % dep)

        contract = _contract_for_port(symbols, port) if port in ports else "?"
        dep_contract = _contract_for_port(symbols, dep) if dep else None
        extra = []
        if "len" in spec:
            extra.append("len=%ss" % spec["len"])
        if spec.get("calc"):
            extra.append("calc=%s" % spec["calc"])
        if spec.get("mode"):
            extra.append("mode=%s" % spec["mode"])

        tag = "OK" if not problems else "INVALID"
        line = "[%s] %s  var=%s port=%s->%s" % (tag, key, var, port, contract)
        if dep:
            line += " dep=%s->%s" % (dep, dep_contract or "?")
        if extra:
            line += "  (%s)" % ", ".join(extra)
        print(line)
        if problems:
            for p in problems:
                print("         ", p)
            bad += 1
        else:
            ok += 1

    print("---")
    print("signals: %d ok, %d invalid (total %d)" % (ok, bad, len(signals)))
    print("symbol ports:", ", ".join(sorted(ports)))
    if bad:
        sys.exit(1)


if __name__ == "__main__":
    check()
