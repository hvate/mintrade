#!/usr/bin/env python3
"""从 CTP SDK 的 ThostFtdcTraderApi.h 生成单测用的空实现 CThostFtdcTraderApi。

用法（在仓库根目录）：
    python3 scripts/gen-ctp-stub-trader-api.py [src/adapters/ctp/<版本>/include/ThostFtdcTraderApi.h]

输出 tests/adapters/ctp_stub_trader_api.h：每个纯虚函数一个空实现（int 返回 0、
指针返回空串、void 什么都不做）。单测从它派生，只覆盖需要行为的函数。
升级 CTP SDK（见 docs/ADAPTERS_UPGRADE.md）后重新生成一次。
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_HEADER = ROOT / "src/adapters/ctp/v6.3.15/include/ThostFtdcTraderApi.h"
OUTPUT = ROOT / "tests/adapters/ctp_stub_trader_api.h"

PURE_VIRTUAL = re.compile(r"virtual\s+([\w\s\*]+?)\s*(\w+)\s*\(([^)]*)\)\s*=\s*0\s*;")


def stub_body(return_type: str) -> str:
    compact = return_type.replace(" ", "")
    if compact == "void":
        return "{}"
    if compact == "int":
        return "{ return 0; }"
    if compact == "constchar*":
        return '{ return ""; }'
    sys.exit(f"unsupported return type: {return_type}")


def main() -> None:
    header = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_HEADER
    text = header.read_bytes().decode("gbk", errors="replace")
    start = text.index("class TRADER_API_EXPORT CThostFtdcTraderApi")
    api = text[start:]

    lines = []
    for match in PURE_VIRTUAL.finditer(api):
        return_type, name, params = (part.strip() for part in match.groups())
        return_type = re.sub(r"\s*\*\s*$", "*", return_type)
        params = re.sub(r"\s+", " ", params)
        params = re.sub(r"\s*\*\s*", "* ", params).replace("* ,", "*,").strip()
        lines.append(f"            {return_type} {name}({params}) override {stub_body(return_type)}")

    if not lines:
        sys.exit("no pure virtual functions found")

    relative = header.resolve().relative_to(ROOT)
    out = f"""/*
 * 2026 Hvate
 * All rights reserved.
 *
 * 单测用的空实现 CThostFtdcTraderApi：每个纯虚函数什么都不做（int 返回 0）。
 * 由 scripts/gen-ctp-stub-trader-api.py 根据 {relative} 生成，不要手改；
 * 升级 CTP SDK 后重新生成。
 */
#ifndef __CTP_STUB_TRADER_API_H__
#define __CTP_STUB_TRADER_API_H__

#include "ThostFtdcTraderApi.h"

namespace ctp_test
{{
    class stub_trader_api_t : public CThostFtdcTraderApi
    {{
        public:
{chr(10).join(lines)}
    }};
}}

#endif
"""
    OUTPUT.write_text(out, encoding="utf-8")
    print(f"{OUTPUT.relative_to(ROOT)}: {len(lines)} functions")


if __name__ == "__main__":
    main()
