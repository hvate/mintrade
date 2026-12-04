from pathlib import Path

ROOT = Path(r"E:\一些项目\mintrade-main")
TRADE = ROOT / "src" / "core" / "trade"

src = TRADE / "order_converged_t.h"
lines = src.read_text(encoding="utf-8").splitlines()

def seg(a, b):
    return "\n".join(lines[a - 1:b])

common = seg(13, 43)
closing = "    } // namespace trade\n} // namespace ploutus\n\n#endif\n"

specs = [
    ("order_types_t.h",
     "order_types_t.h — Ts 准入决策的只读类型与保证金估算。",
     "__PLOUTUS_OMS_ORDER_TYPES_T__",
     seg(45, 153)),
    ("order_rules_t.h",
     "order_rules_t.h — Ts 准入规则链，check 只读、不改订单与账本。",
     "__PLOUTUS_OMS_ORDER_RULES_T__",
     seg(155, 355)),
    ("order_ledger_t.h",
     "order_ledger_t.h — Ts 唯一账本：持仓快照、在途订单与原子清算。",
     "__PLOUTUS_OMS_ORDER_LEDGER_T__",
     seg(357, 993)),
    ("order_router_t.h",
     "order_router_t.h — 回报路由：weak_ptr 表 + 锁外回调。",
     "__PLOUTUS_OMS_ORDER_ROUTER_T__",
     seg(995, 1045)),
]

for name, desc, guard, body in specs:
    content = (
        "/*\n"
        " * 2026 Hvate\n"
        " * All rights reserved.\n"
        " *\n"
        " * " + desc + "\n"
        " */\n"
        "#ifndef " + guard + "\n"
        "#define " + guard + "\n"
        "\n" + common + "\n\n" + body + "\n\n" + closing
    )
    (TRADE / name).write_text(content, encoding="utf-8", newline="\n")
    print("wrote", name, len(content.splitlines()), "lines")

p = TRADE / "trade_server_t.h"
t = p.read_text(encoding="utf-8")
old = '#include "order_converged_t.h"'
new = ('#include "order_ledger_t.h"\n'
       '#include "order_router_t.h"\n'
       '#include "order_rules_t.h"\n'
       '#include "order_types_t.h"')
assert old in t, "trade_server_t.h include not found"
p.write_text(t.replace(old, new), encoding="utf-8", newline="\n")
print("updated trade_server_t.h")

p = TRADE / "strategy_manager_t.h"
t = p.read_text(encoding="utf-8")
old = '#include "order_converged_t.h"'
new = ('#include "ploutus/interface/receptor_i.h"\n'
       '#include "protobuf/order_t.pb.h"')
assert old in t, "strategy_manager_t.h include not found"
p.write_text(t.replace(old, new), encoding="utf-8", newline="\n")
print("updated strategy_manager_t.h")

src.unlink()
print("deleted order_converged_t.h")
