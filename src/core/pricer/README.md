# Pricer 层（`src/core/pricer/`）

**Pricer 层**是 ploutus 中消费行情与因子、驱动策略或研究工具的上层模块（历史命名「定价/策略」，实际涵盖 tick/bar 结构、条件单、回调式 Pricer、落盘工具与 **Strategy 执行子目录**）。命名空间根为 `ploutus::pricer`；主策略实现位于 **[`strategy/`](strategy/)**（`ploutus::pricer::strategy`）。

Python 绑定在 [`prc.py`](../../python/scripts/prc.py)（`Strategy`、`PricerX`、`TickDumper`、`SignalDumper` 等），经 `libc_mod.so` 调用本目录 C++ 类型。

---

## 1. 模块定位

| 层次 | 目录 | 职责 |
|------|------|------|
| 行情接入 | `exchange/` | `Md` / `MdReplayer`、柜台适配器 |
| 因子服务 | `signal/` | Signal Server（`signal_server_t`），算因子、`PUB_SIG` |
| 订单服务 | `trade/` | Trade Server（`trade_server_t`），路由 `PLC_ORD` / `ORD_STS` |
| **Pricer（本目录）** | `pricer/` | 消费 Signal Server 本地订阅；工具类与 **Strategy** |
| 回测适配 | `bridge/` | 录播 + 仿真 TD 统计 PnL（包装同一 `regression_t` 核心） |

策略 **不直连 Md**：`strategy/subscriber_t` 向 Signal Server 发 `SUB_SYM` / `SUB_SIG`（`is_local=true`），与 [signal/README.md](../signal/README.md) 本地路径一致。下单经 `order_handler_t` → Trade Server → Td。

**执行细节**（`regression_t`、`pricer_type`、订单链、配置字段）→ **[strategy/README.md](strategy/README.md)**。

---

## 2. 目录结构

```
src/core/pricer/
├── tick_t.* / bar_t.*           # Tick / Bar 结构
├── broker_t.*                   # FIX 风格辅助（未编入 ploutus_core，见 §5）
├── signal_tester_t.cpp          # FIX 实验（未编入构建）
└── strategy/                    # Strategy 执行层 → strategy/README.md
    ├── regression_t.* + pricer_mode_t.* + modes/*_mode_t.cpp
    ├── order_handler_t.* / losswin_handler_t.*
    ├── position_monitor_t.* / subscriber_t.*
    └── signal_dumper_t.* / model_dumper_t.*
```

公共头文件 symlink：`include/ploutus/pricer/`（运行 `scripts/create-include-symlinks.sh` 后可用）。

---

## 3. 与 Signal Server / Trade Server / regression 的连接

```
Md（md_exchange / MdReplayer）
    ↓ PUB_MKT
Signal Server（signal_server_t）   ← calc_t 按 signals.conf 算因子
    ↓ PUB_SIG / 本地 cacher 脉冲（is_local=true）
Pricer / Strategy（regression_t）  ← strategy/
    ↓ PLC_ORD / ABT_ORD（order_handler_t）
Trade Server（trade_server_t）
    ↓
Td（td_exchange / TdRander / TdMarket / 仿真 TD）
```

| 组件 | 本目录中的角色 |
|------|----------------|
| `subscriber_t` | 策略基类：向 Signal Server 订阅 symbol + signal（本地） |
| `regression_t` | 主策略：`recv` 分发 tick/因子/回报，按 `pricer_type` 调子逻辑 |
| `order_handler_t` | 挂单表、GFD/IOC 报单、向 Trade Server 发 `PLC_ORD` |
| `losswin_handler_t` | 可选链：止盈止损（部分 `pricer_type`） |
| `position_monitor_t` | 持仓、PnL、滑点 |
| `signal_dumper_t` | tick + 因子写入 `*.market_update`（路径 B 回测） |
| `callback_pricer_t` | 轻量回调 Pricer，适合 Python 原型 |

Python 典型组装：

```python
ts = mkt.Ts(td)
ss = mkt.Ss(md)
strat = prc.Strategy(STRATEGY_NAME, TRADING_DAY, ts, ss)
strat.start()
md.run()   # 或实盘 Md 回调驱动
```

C++ 对等：`regression_t::new_strategy(name, day, ts, ss)` → `start()` → `md->run()`。

---

## 4. 非 strategy 工具类

`tick_dumper_t`、`query_dumper_t`、`cond_trader_t`、`callback_*` 已移到 [`src/core/tools/`](../tools/)（命名空间仍是 `ploutus::pricer`，头文件写 `#include <ploutus/tools/...>`）；`signal_dumper_t`、`model_dumper_t` 还在本目录。

| 类 | 用途 | Python | 示例 |
|----|------|--------|------|
| `tick_dumper_t` | tick → FileSysDb | `prc.TickDumper` | `replay.py`、`demo_tick_replay_dump` |
| `query_dumper_t` | 查询落盘 | `prc.QueryDumper` | `query_contract.py`、`demo_query_dumper_commission`、`demo_query_dumper_position` |
| `cond_trader_t` | 条件单 | `prc.CondTrader` | — |
| `callback_pricer_t` | 订阅 + 报单回调 | `prc.PricerX` | `test_pricerx.py`、`test_ctp.py`、`demo_pricerx_callback`；`place_order` 参数见 [PROTOBUF.md](../../../docs/PROTOBUF.md#python-pricerxplace_order直连-td) |
| `signal_dumper_t` | 因子录播 | `prc.SignalDumper` | `dump_market_update.py` |
| `model_dumper_t` | 模型快照 | `prc.ModelDumper` | — |

这些类 **不经过** `regression_t`，但共用同一 Signal Server / Md 消息模型。

---

## 5. 未编入 `ploutus_core` 的源码

| 文件 | 说明 |
|------|------|
| `broker_t.cpp` | 依赖 [`fix/`](../fix/) 的 `NewOrderSingle` / `ExecutionReport`；FIX 通道实验，与 Trade Server 的 Protobuf 主路径并行 |
| `signal_tester_t.cpp` | 引用 `fix/market_data/*`（已恢复）；与现行 Protobuf `tick_dumper_t` **不可同编** |

详见 [core/README.md](../README.md) §「未编入 ploutus_core 的源码」。

---

## 6. 配置

Strategy 与 dumper 依赖 [CONFIG.md](../../../docs/CONFIG.md) 四类 JSON（示例在 `src/examples/python/`）：

| conf 段 | 文件 | 解析器 |
|---------|------|--------|
| `signal` | `signals.conf` | `signal_parser_t` |
| `symbol` | `symbol_list.conf` | `symbol_parser_t` |
| `strategy` | `strategy.conf` / `strategy_info.conf` | `strategy_parser_t` |
| `risk` | `risk.conf` | `trade/risk/risk_config_t`（Ts 构造 / `reload_config` 时读） |

C++ demo 通过 [`demo_common.hpp`](../../examples/cpp/demo_common.hpp) 的 `load_backtest_configs()` / `load_signal_configs()` 加载。

---

## 7. 示例与回测

### C++ demo（`src/examples/cpp/`）

| 可执行文件 | 说明 |
|------------|------|
| [`demo_regression_construct`](../../examples/cpp/backtest/demo_regression_construct.cpp) | 仅构造 `regression_t`（smoke，不跑 Md） |
| [`demo_pricer_order_handler`](../../examples/cpp/backtest/demo_pricer_order_handler.cpp) | `order_handler_t` 本地订阅 + 短回放 + 报单 |
| [`demo_strategy_dry_run`](../../examples/cpp/backtest/demo_strategy_dry_run.cpp) | 全链路回放，Td dry-run（只打日志、拒单） |
| `demo_historical_tick_replay` | 完整回放 + TdRander 成交 |
| `demo_live_trading_system` | 同上 + 监控输出 / `TdMarket` 选项 |
| `demo_pricerx_callback` | `callback_pricer_t`（非 regression） |

构建与运行见 [examples/cpp/README.md](../../examples/cpp/README.md)。

### Python / 回测

| 路径 | 文档 |
|------|------|
| `trade_server.py`、`run_factor_replay.py` | [BACKTEST.md](../../../docs/BACKTEST.md) |
| `dump_market_update.py` → `run_factor_backtest.py` | 路径 B（`SignalDumper` + bridge） |
| bridge 回测 | [bridge/README.md](../backtest/bridge/README.md) |

### 单测

[`tests/strategy/`](../../../tests/strategy/)：`[regression]`、`[order_handler]` 等标签；见 [strategy/README.md §9](strategy/README.md#9-测试)。

---

## 8. 相关文档

| 文档 | 内容 |
|------|------|
| **[strategy/README.md](strategy/README.md)** | `regression_t`、`pricer_type`、Python 绑定、与 bridge 区别 |
| [signal/README.md](../signal/README.md) | Signal Server、`signals.conf`、local `SUB_SIG` |
| [signal/algorithm/README.md](../signal/algorithm/README.md) | 12 种因子 `var` 算法 |
| [BACKTEST.md](../../../docs/BACKTEST.md) | 带因子回测路径 A/B、C++ demo 对照 |
| [CONFIG.md](../../../docs/CONFIG.md) | 四类 JSON 字段 |
| [MODULES.md](../../../docs/MODULES.md) | 模块中文名与缩写 |
| [LEARNING.md](../../../docs/LEARNING.md) | Phase 4 策略层学习路径 |
| [examples/README.md](../../examples/README.md) | Python/C++ 示例索引 |
