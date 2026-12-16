#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""交互式生成 demo_ctp_live 所需的 5 个配置文件。

用法:
    python3 scripts/generate_live_configs.py
    python3 scripts/generate_live_configs.py --output-dir /shared
    python3 scripts/generate_live_configs.py --output-dir /tmp/live-conf --dry-run

对每个字段先打印默认值（来自仓库 config/ 样本），直接回车即采用。
写完会逐个回读并做 JSON 解析与必填字段校验。
密码和 authcode 输入时不回显、打印时遮掉；ctp_config.json 里有密码，写成只有属主能读写（600），不要提交进 git。
"""
import argparse
import getpass
import json
import os
import sys

SECRET_KEYS = ("password", "authcode")


SIGNAL_VARS = [
    "bv", "rel", "return", "tv", "vi", "wd", "dv", "ov", "do", "ts", "bd", "bo",
]
PRICER_TYPES = [
    "NEXT_TICK_MR", "SAME_TICK_PATS", "SAME_TICK_TAKER", "NEXT_TICK_MR_BIG_SIG",
    "NEXT_TICK_SWING", "NEXT_TICK_TOP", "BAR_INTERVAL", "VOLUME_BAR",
    "VOLUME_REVERSE", "DAILY_PLAIN", "BAR_TOP", "INTRADAY_VOLUME",
    "EARLY_NEXT_TICK_MR",
]


def ask_text(prompt, default=""):
    hint = " [{}]".format(default) if default != "" else ""
    while True:
        line = input("{}{}: ".format(prompt, hint)).strip()
        if line:
            return line
        if default != "":
            return default
        print("  !!不能为空，请重新输入")


def ask_secret(prompt, default=""):
    """密码类字段：输入不回显，默认值也不显示。"""
    hint = " [回车用示例占位值]" if default != "" else ""
    while True:
        line = getpass.getpass("{}{}: ".format(prompt, hint)).strip()
        if line:
            return line
        if default != "":
            return default
        print("  !!不能为空，请重新输入")


def ask_int(prompt, default):
    while True:
        line = input("{} [{}]: ".format(prompt, default)).strip()
        if not line:
            return default
        try:
            return int(line)
        except ValueError:
            print("  !!需要整数，请重新输入")


def ask_float(prompt, default):
    while True:
        line = input("{} [{}]: ".format(prompt, default)).strip()
        if not line:
            return default
        try:
            return float(line)
        except ValueError:
            print("  !!需要数字，请重新输入")


def ask_bool(prompt, default):
    while True:
        line = input("{} [{}] (y/n): ".format(prompt, "y" if default else "n")).strip().lower()
        if not line:
            return default
        if line in ("y", "yes", "true", "1"):
            return True
        if line in ("n", "no", "false", "0"):
            return False
        print("  !!请输入 y 或 n")


def ask_choice(prompt, choices, default):
    while True:
        print("  {}: {}".format(prompt, ", ".join(choices)))
        line = input("  {} [{}]: ".format(prompt, default)).strip()
        if not line:
            return default
        if line in choices:
            return line
        print("  !!不在可选列表中，请重新输入")


def ask_csv(prompt, default):
    """逗号分隔的字符串列表。"""
    line = input("{} [{}]: ".format(prompt, ", ".join(default))).strip()
    if not line:
        return list(default)
    return [x.strip() for x in line.split(",") if x.strip()]


def ask_map(prompt, default):
    """逗号分隔的 k=v 列表 → dict（值转 float）。"""
    def fmt(d):
        return ", ".join("{}={}".format(k, v) for k, v in d.items())

    while True:
        line = input("{} [{}]: ".format(prompt, fmt(default))).strip()
        if not line:
            return dict(default)
        result = {}
        bad = False
        for item in line.split(","):
            item = item.strip()
            if not item:
                continue
            if "=" not in item:
                print("  !!格式应为 k=v，收到: {}".format(item))
                bad = True
                break
            k, v = item.split("=", 1)
            k, v = k.strip(), v.strip()
            try:
                result[k] = float(v)
            except ValueError:
                print("  !!值需要数字，收到: {}".format(item))
                bad = True
                break
        if not bad:
            return result


def collect_ctp_config():
    print("\n=== 1/5 ctp_config.json ===")
    md = {
        "type": "ctp",
        "ip": ask_text("  Md 前置地址", "tcp://182.254.243.31:30011"),
        "broker": ask_text("  Md BrokerID", "9999"),
        "user": ask_text("  Md 账号", "YOUR_MD_USER"),
        "password": ask_secret("  Md 密码", "YOUR_MD_PASSWORD"),
    }
    td = {
        "type": "ctp",
        "ip": ask_text("  Td 前置地址", "tcp://182.254.243.31:30001"),
        "broker": ask_text("  Td BrokerID", "9999"),
        "user": ask_text("  Td 账号", "YOUR_TD_USER"),
        "password": ask_secret("  Td 密码", "YOUR_TD_PASSWORD"),
    }
    if ask_bool("  是否填写 appid/authcode（CTP 认证需要）", True):
        td["appid"] = ask_text("  Td appid", "simnow_client_test")
        td["authcode"] = ask_secret("  Td authcode", "0000000000000000")
    md_name = ask_text("  exchanges 中 Md 条目的 key", "md_ctp")
    td_name = ask_text("  exchanges 中 Td 条目的 key", "td_ctp")
    return {
        "name": "CTP live config generated by generate_live_configs.py",
        "exchanges": {md_name: md, td_name: td},
        "run": {"md_exchange": md_name, "td_exchange": td_name},
    }


def collect_symbol_config():
    print("\n=== 2/5 symbol_list.conf ===")
    symbols = {}
    while True:
        sym = ask_text("  品种 symbol（如 rb；输入空行结束添加）", "rb")
        contract = ask_text("  当前主力合约（实盘必须未过期）", "rb2705")
        symbols[sym] = {
            "symbol": sym,
            "contract": contract,
            "ticksize": ask_float("  ticksize", 1),
            "multiplier": ask_float("  multiplier（合约乘数，螺纹钢每手 10 吨）", 10),
            "commission": ask_float("  commission（percentage 为成交额比例，fixed 为每手元数）", 0.0001),
            "mode": ask_text("  commission mode", "percentage"),
        }
        # 写了 max_price / min_price，Ts 就按这对固定值拒单，每个交易日都得改；实盘一般不写
        if ask_bool("  是否写固定涨跌停价（Ts 按它拒单，每天要改；实盘选 n）", False):
            symbols[sym]["max_price"] = ask_float("  max_price（涨停价）", 0.0)
            symbols[sym]["min_price"] = ask_float("  min_price（跌停价）", 0.0)
        if not ask_bool("  继续添加品种", False):
            break
    return symbols


def collect_signal_config(symbols):
    print("\n=== 3/5 signals.conf ===")
    result = {}
    while True:
        name = ask_text("  信号名称（输入空行结束添加）", "")
        if name == "":
            if not result:
                print("  !!至少需要一个信号")
                continue
            break
        var = ask_choice("  var（因子类型）", SIGNAL_VARS, "bv")
        calc_default = "TYPE" if var == "tv" else "DIFF"
        calc = ask_text("  calc（bv 用 DIFF/RATIO；tv 用 TYPE/PXDIFF）", calc_default)
        pwr_default = "LINEAR" if var == "bv" else ""
        pwr = ask_text("  pwr（LINEAR/SQRT/LOG；rel 忽略）", pwr_default)
        mode = ask_choice("  mode", ["SELF", "SHIFT", "AVG"], "SHIFT")
        length = ask_int("  len（窗口长度）", 1 if var == "bv" else 5)
        port = ask_text("  port（品种 symbol，须在 symbol_list.conf 中）", list(symbols.keys())[0])
        if port not in symbols:
            print("  !!port {} 不在 symbol_list 中，已改为 {}".format(port, list(symbols.keys())[0]))
            port = list(symbols.keys())[0]
        entry = {
            "name": name,
            "len": length,
            "var": var,
            "calc": calc,
            "type": "src",
            "port": port,
        }
        if pwr:
            entry["pwr"] = pwr
        if ask_bool("  是否需要 dep（依赖品种）", False):
            entry["dep"] = ask_text("  dep", port)
        if ask_bool("  是否需要 field", False):
            entry["field"] = ask_text("  field", "")
        result[name] = entry
        if not ask_bool("  继续添加信号", True):
            break
    return result


def collect_strategy_config(symbols, signals):
    print("\n=== 4/5 strategy_info.conf ===")
    name = ask_text("  策略名称（须与 PLOUTUS_STRATEGY 一致）", "regression.smoke")
    pricer = ask_choice("  pricer_type", PRICER_TYPES, "NEXT_TICK_MR")
    symbol = ask_text("  trade_symbol", list(symbols.keys())[0])
    if symbol not in symbols:
        print("  !!trade_symbol 不在 symbol_list 中，已改为 {}".format(list(symbols.keys())[0]))
        symbol = list(symbols.keys())[0]

    strat = {
        "pricer_type": pricer,
        "trade_symbol": symbol,
        "size": ask_int("  size（每次下单手数）", 2),
        "take": ask_float("  take", 0.8),
        "low_take": ask_float("  low_take", 0.4),
        "stop_loss": ask_float("  stop_loss", 5),
        "take_profit": ask_float("  take_profit", 10),
        "max_loss": ask_float("  max_loss（tick 数，运行时 ×ticksize×multiplier×size）", 3000.0),
        "unrealized_max_loss": ask_float("  unrealized_max_loss（tick 数）", 1000.0),
        "freeze_seconds": ask_int("  freeze_seconds", 300),
        "big_sig_type": ask_choice("  big_sig_type", ["fixed", "max_open"], "fixed"),
        "big_sig_pos": ask_float("  big_sig_pos", 1.0),
        "big_sig_neg": ask_float("  big_sig_neg", -1.0),
        "model_type": ask_choice("  model_type", ["delta", "return"], "delta"),
        "signal_time": ask_choice("  signal_time", ["exchange", "local"], "exchange"),
        "stime": ask_text("  stime", "09:00:00"),
        "etime": ask_text("  etime", "23:00:00"),
        "trading_hours": ask_csv("  trading_hours（逗号分隔；上期所 10:15-10:30 休息，rb 夜盘 23:00 收）",
                                 ["09:00-10:15", "10:30-11:30", "13:30-15:00", "21:00-23:00"]),
        "force_flat_seconds": ask_int("  force_flat_seconds", 60),
        "force_flat_times": ask_csv("  force_flat_times（逗号分隔，须落在交易时段内）",
                                    ["14:57:00", "22:57:00"]),
        "exec_mode": ask_text("  exec_mode", "GFD_LIMIT"),
        "soft_alert": ask_float("  soft_alert（tick 倍数）", 10),
        "hard_alert": ask_float("  hard_alert（tick 倍数）", 5),
    }
    # has_max_min 只看有没有这个键（写成 false 也算开）：开了就用 symbol_list 的固定涨跌停，不写则取行情里当天的涨跌停
    if ask_bool("  has_max_min（用 symbol_list 的固定涨跌停；实盘选 n，取行情里的）", False):
        strat["has_max_min"] = True

    coeff = {}
    for sig_name in signals:
        coeff[sig_name] = ask_float("  signals[{}] 权重".format(sig_name), 0.5)
    strat["signals"] = coeff
    return {name: strat}


def collect_risk_config(symbols):
    print("\n=== 5/5 risk.conf ===")
    risk = {
        "total_margin": ask_float("  total_margin（保证金预算）", 600000),
        "capital_check_seconds": ask_int("  capital_check_seconds（盘中查资金对账间隔，0 不查）", 60),
        "capital_check_tolerance": ask_float("  capital_check_tolerance", 0.05),
        "default_max_orders": ask_int("  default_max_orders（每合约每天报单上限，0 不限）", 400),
        "default_max_cancels": ask_int("  default_max_cancels（每合约每天撤单上限，0 不限）", 400),
        "max_daily_loss": ask_float("  max_daily_loss（当日亏损到此停止开仓，0 不查）", 30000),
        "default_max_size": ask_int("  default_max_size", 50),
        "default_max_net_size": ask_int("  default_max_net_size", 50),
    }
    for key, default in (
        ("max_size", {k: 20 for k in symbols}),
        ("max_net_size", {k: 20 for k in symbols}),
        ("margin", {k: 0.1 for k in symbols}),
        ("close_order", {k: 2 for k in symbols}),
        ("max_orders", {k: 300 for k in symbols}),
        ("max_cancels", {k: 300 for k in symbols}),
    ):
        risk[key] = ask_map("  {}（k=v 逗号分隔）".format(key), default)

    sym0 = list(symbols.keys())[0]
    contract0 = symbols[sym0]["contract"]
    for key in ("long_yesterday", "long_today", "short_yesterday", "short_today"):
        if ask_bool("  是否填写 {}（填了 Ts 就不用 CTP 查回来的持仓；实盘选 n）".format(key), False):
            risk[key] = ask_map("  {}（k=v，key 为合约）".format(key), {contract0: 0})
    return risk


def validate(data):
    """返回问题列表；空列表表示通过。"""
    issues = []
    ctp = data["ctp_config.json"]
    exchanges = ctp.get("exchanges", {})
    run = ctp.get("run", {})
    for key in ("md_exchange", "td_exchange"):
        name = run.get(key, "")
        if name not in exchanges:
            issues.append("ctp_config.json: run.{} = {} 不在 exchanges 中".format(key, name))
    td = exchanges.get(run.get("td_exchange", ""), {})
    if not td.get("ip") or not td.get("user") or not td.get("password"):
        issues.append("ctp_config.json: td 缺少 ip/user/password")

    symbols = data["symbol_list.conf"]
    if not symbols:
        issues.append("symbol_list.conf: 至少需要 1 个品种")
    for sym, info in symbols.items():
        for key in ("contract", "ticksize", "multiplier"):
            if not info.get(key):
                issues.append("symbol_list.conf: {}.{} 缺失".format(sym, key))

    signals = data["signals.conf"]
    if not signals:
        issues.append("signals.conf: 至少需要 1 个信号")
    for name, info in signals.items():
        if info.get("var") not in SIGNAL_VARS:
            issues.append("signals.conf: {}.var={} 非法".format(name, info.get("var")))
        if info.get("port") not in symbols:
            issues.append("signals.conf: {}.port={} 不在 symbol_list 中".format(name, info.get("port")))

    for name, strat in data["strategy_info.conf"].items():
        required = [
            "pricer_type", "trade_symbol", "size", "take", "low_take", "stop_loss",
            "take_profit", "max_loss", "unrealized_max_loss", "freeze_seconds",
            "big_sig_pos", "big_sig_neg", "big_sig_type", "model_type",
            "stime", "etime", "trading_hours", "force_flat_seconds",
            "force_flat_times", "signals", "exec_mode", "soft_alert", "hard_alert",
        ]
        for key in required:
            if key not in strat:
                issues.append("strategy_info.conf: {}.{} 缺失（会被 require_param 拒绝）".format(name, key))
        if strat.get("pricer_type") not in PRICER_TYPES:
            issues.append("strategy_info.conf: {}.pricer_type={} 非法".format(name, strat.get("pricer_type")))
        if strat.get("trade_symbol") not in symbols:
            issues.append("strategy_info.conf: {}.trade_symbol 不在 symbol_list 中".format(name))
        for sig in strat.get("signals", {}):
            if sig not in signals:
                issues.append("strategy_info.conf: {}.signals 引用了未定义信号 {}".format(name, sig))
        for flat in strat.get("force_flat_times", []):
            if flat > strat.get("etime", ""):
                issues.append("strategy_info.conf: force_flat_times={} 晚于 etime={}，永不触发".format(
                    flat, strat.get("etime")))

    risk = data["risk.conf"]
    for key in ("total_margin", "default_max_size", "default_max_net_size"):
        if key not in risk:
            issues.append("risk.conf: {} 缺失".format(key))
    return issues


def masked(obj):
    """打印用的副本：密码类字段换成 ******。"""
    if isinstance(obj, dict):
        return {k: ("******" if k in SECRET_KEYS and v else masked(v)) for k, v in obj.items()}
    if isinstance(obj, list):
        return [masked(v) for v in obj]
    return obj


def has_secret(obj):
    if isinstance(obj, dict):
        return any((k in SECRET_KEYS and v) or has_secret(v) for k, v in obj.items())
    if isinstance(obj, list):
        return any(has_secret(v) for v in obj)
    return False


def write_files(data, out_dir, dry_run):
    os.makedirs(out_dir, exist_ok=True)
    written = []
    for name, obj in data.items():
        path = os.path.join(out_dir, name)
        text = json.dumps(obj, ensure_ascii=False, indent=4) + "\n"
        print("\n--- {} ---".format(path))
        print(json.dumps(masked(obj), ensure_ascii=False, indent=4))
        if dry_run:
            print("[dry-run] 未写盘")
            continue
        tmp = path + ".tmp"
        # 有密码的文件只给属主读写；先建成 600 再写内容，避免短暂可读
        mode = 0o600 if has_secret(obj) else 0o644
        if os.path.exists(tmp):
            os.remove(tmp)
        fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL, mode)
        os.fchmod(fd, mode)
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            f.write(text)
        os.replace(tmp, path)
        # 回读校验：能 parse 且内容一致才算成功
        with open(path, "r", encoding="utf-8") as f:
            back = json.load(f)
        if back != obj:
            raise RuntimeError("回读校验失败: {}".format(path))
        written.append(path)
    return written


def main():
    parser = argparse.ArgumentParser(description="交互式生成 demo_ctp_live 配置文件")
    parser.add_argument("--output-dir", default="/shared", help="输出目录（默认 /shared）")
    parser.add_argument("--dry-run", action="store_true", help="只打印不写盘")
    args = parser.parse_args()

    print("demo_ctp_live 配置生成器")
    print("输出目录: {}".format(args.output_dir))
    print("直接回车采用方括号中的默认值。")

    ctp = collect_ctp_config()
    symbols = collect_symbol_config()
    signals = collect_signal_config(symbols)
    strategy = collect_strategy_config(symbols, signals)
    risk = collect_risk_config(symbols)

    data = {
        "ctp_config.json": ctp,
        "symbol_list.conf": symbols,
        "signals.conf": signals,
        "strategy_info.conf": strategy,
        "risk.conf": risk,
    }

    issues = validate(data)
    if issues:
        print("\n!! 校验未通过，未写盘：")
        for i in issues:
            print("  - {}".format(i))
        return 1

    print("\n校验通过，准备写入 {} 个文件。".format(len(data)))
    if not args.dry_run and not ask_bool("确认写入", False):
        print("已取消")
        return 0

    written = write_files(data, args.output_dir, args.dry_run)
    if not args.dry_run:
        print("\n完成，写入 {} 个文件：".format(len(written)))
        for p in written:
            print("  {}".format(p))
    return 0


if __name__ == "__main__":
    sys.exit(main())
