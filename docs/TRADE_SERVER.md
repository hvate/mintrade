# Trade Server（`trade_server_t` / `mkt.Ts`）

> **权威范围**：Trade Server 下单/撤单链、`local_id` 映射、风控与查询。全链路阶段见 [E2E_PIPELINE.md](E2E_PIPELINE.md)；因子→发单细节见 [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)。

**Trade Server（Ts）** 是策略与 **Trader（Td）** 之间的中间层：分配策略 **local_id**、执行风控规则链、维护唯一账本、路由回报、转发查询。C++：[`trade_server_t.cpp`](../src/core/trade/trade_server_t.cpp)；Python：`mkt.Ts(td)`。

---

## 在链路中的位置

```mermaid
flowchart LR
    Strat["Strategy / PricerX\nregression_t"]
    Ts["trade_server_t\nmkt.Ts"]
    Td["td_exchange_t\nmkt.Td / TdRander"]
    Strat -->|"PLC_ORD / ABT_ORD"| Ts
    Ts -->|"PLC_ORD / ABT_ORD / QUE_ORD"| Td
    Td -->|"ORD_STS / POS_STS / CUSCAP_STS"| Ts
    Ts -->|"ORD_STS"| Strat
```

---

## 内部组件

Ts 由三块构成：

| 组件 | 文件 | 职责 |
|------|------|------|
| `rule_chain_t` | `order_rules_t.*` | 准入规则链：价格限制 → 开平方向和可平量 → 持仓上限 → 保证金 → 自成交 |
| `order_ledger_t` | `order_ledger_t.*` | **唯一权威账本**：在途单、总仓/保证金、按 owner 的策略持仓、id 双向映射 |
| `order_router_t` | `order_router_t.*` | `local_id → receptor` 回报路由（weak_ptr 表 + 锁外回调） |

构造（`new_trade_server`）按上述顺序注册 5 条规则。`allow_close_today` 传入账本，决定平今是否计入可用持仓。

一次下单在 Trade Server 工作线程上的执行顺序：

```
ledger_->view(contract) → rules_.check(context)
  → ledger_->place(id, decision, ...) → router_->add(id, receptor)
  → td_adapter_->send(msg, td_order_receptor)
```

风控拒单不进账本、不登记 receptor、不转发 Td，策略立即收到 `ORD_STS/REJECT`。规则链给出多段（反手拆单）时，每段作为一笔子单各自进账本、发 Td，回报汇总成一笔发给策略，见 [§开平方向与反手拆单](#开平方向与反手拆单)。

---

## `send`：策略 → Ts → Td

所有 public 入口只把命令投递到 mailbox 后立即返回，由唯一工作线程串行执行（见 §线程与并发）。

| 入站 `msg_t` | 行为 |
|--------------|------|
| **`PLC_ORD`** | 分配系统订单号，风控通过后登记在途和回报路由。Td 持有逐单回报接收者。 |
| **`BAT_PLC_ORD`** | 保留批量入口，按原顺序逐笔分配订单号、风控和转发。 |
| **`ABT_ORD`** | 校验下单者与系统订单号。柜台撤单标识齐全后发送一次，收到明确撤单拒绝后允许重试。其他策略、未知或已结束的订单向请求方返回本地 `REJECT`。 |
| **`EXT_ABT`** | 按 `exchange_id` 外部撤单；**不**查映射表，原样转发 Td；**`receptor` 透传**（调用方 receptor，非 Ts）。未知交易所单号时 Td 记入 `ext2receptor_`，回报可**绕过** Ts |
| **`QUE_ORD`** | 查询请求 **透传** Td（`QueryDumper`、手工查询） |

日志前缀：`[trade_server]`。

---

## `recv`：Td → Ts → 策略

| 入站 `msg_t` | 行为 |
|--------------|------|
| **`ORD_STS`** | 逐单回报接收者携带系统订单号。首条含 Td 单号的回报可建立映射。重复确认同一映射有效，编号冲突拒绝处理。策略收到 `apply_report` 的结果，`local_id` 是系统订单号，`volume` 和 `cancel` 是本次实际增量。 |
| **`POS_STS`** | 首次成功回报通过 `ledger_->on_position` 应用，标记 `position_snapshot_applied_`。启动查询随后请求资金快照。查询失败可重试，重复成功回报忽略。 |
| **`CUSCAP_STS`** | 首次成功回报通过 `ledger_->on_capital` 应用，标记 `capital_snapshot_applied_`。配置了正值 `total_margin` 时继续使用该预算。之后的成功回报（盘中定时查资金）只做对账（`order_ledger_t::check_capital`），不改预算。 |
| 其它 | `unexpected msg` 警告 |

`avg_filled_px`：Td 回报常为 0，Ts 合并时 **保留** 策略侧已有均价。

---

## local_id 映射（要点）

1. 系统订单号来自进程内单调序列。C++ 调用方可用 `submit_order()` 取得已入队的单号，风控和柜台结果仍通过回报通知。
2. 逐单接收者把系统订单号随回报投递给 Ts。Td 的 `local_id` 表示柜台侧编号，Ts 用它建立双向映射。直接向 Ts 投递的 `ORD_STS` 会被丢弃，即使该柜台单号已绑定。
3. 策略回报和普通撤单的 `local_id` 都表示系统订单号。`exchange_id` 仍表示交易所单号。
4. 终态清理映射和逐单接收者。发送异常且结果不明确时保留在途占用。进程重启后的订单恢复需要持久化映射和柜台对账。

### 发送异常后的对账

`pending_requests()` 可在 C++ 或 Python 的 `Ts` 实例上查询。返回值按系统订单号区分待确认的下单和撤单。交易服务保留订单占用，每三秒轮询一笔待核对订单。适配器通过 `order_recovery_i` 实现主动查询。

CTP 使用下单交易日、前置号、会话号、合约和 OrderRef 匹配委托。有成交的委托须再按交易所、OrderSysID 和成交编号核对成交明细，回放通过原逐单接收者进入同一记账路径。重复成交按成交编号去重。撤单结果未知时，普通在途快照仍保留待确认标记，明确撤单拒绝或订单终态才能解除。缺少可核对的柜台身份、查询无匹配或适配器缺少查询能力时，待确认记录继续保留，供运营核对。

### 终态回报对不上账本

柜台的终态回报（`done=true`）若累计量和账本对不上，账本拒收：比如成交回退、超出委托量、剩余量不为 0、成交加撤单不等于委托量。Ts 不按它结单，因为订单可能其实还挂着，之后的成交还要落账。订单和它占的保证金都保留，策略这期间收不到终态。

1. **ERROR 日志**：`terminal report inconsistent with ledger ...`，带回报和账本两边的成交、撤单、剩余量。
2. **向柜台查单**：订单进入待核对表，与上面「发送异常」的请求一起每三秒轮询一笔。适配器实现了 `order_recovery_i` 时会向柜台查询；查回能对上的终态就正常结单、释放占用、回报策略。
3. **持续提醒**：每轮询 20 次（约 1 分钟）再打一条 `order still unresolved ...` ERROR。`reconcile=unsupported` 表示适配器不能查单，只能人工处理。
4. **人工处理**（C++，Python 尚未绑定）：
   - `unresolved_orders()` 列出待核对订单，包括委托量、账本已确认的成交和撤单、最近一条被拒收的回报、已轮询次数和持续时间。
   - 向柜台确认订单已结束后，调 `force_complete_order(ts_id, filled_lots, avg_filled_px)` 结单。`filled_lots` 是柜台确认的累计成交手数（不带符号）；比账本多出成交时必须给整单成交均价。全部成交回 `FILLED`，否则回 `CANCEL`。
   - 越界或缺均价时返回 `false` 并打 ERROR，订单保持原样。

只有订单真正结单才离开待核对表。重复的旧回报、撤单拒绝通知也能通过账本校验，但说明不了订单的去向。未完结的回报对不上多半是乱序到达的旧回报，只打 WARN，订单按已确认的累计量继续。

单测覆盖：[`tests/trade/trade_server_test.cpp`](../tests/trade/trade_server_test.cpp) — `./ut "[trade_server]"`、`./ut "[reconcile]"`。

---

## 开平方向与反手拆单

`direction_rule_t` 决定每笔单的开平方向。可平手数是反向持仓扣掉在途平仓：卖单看多头、买单看空头，昨仓、今仓分开算；`allow_close_today=false` 时今仓不可平。

**显式平仓**：

| 策略下的方向 | 处理 |
|--------------|------|
| `CLOSE` | 昨仓够平整笔就平昨，否则今仓够就平今；都不够但合起来够，拆成「平昨（昨仓全部）+ 平今（其余）」；合起来也不够拒单 `POSITION_MISMATCH` |
| `CLOSE_YESTERDAY` / `CLOSE_TODAY` | 对应仓位够就照下，不够拒单，不拆 |

**开仓单**（`OPEN`）按 `risk.conf` 的 `close_order`（[CONFIG.md](CONFIG.md#close_order-取值)）决定先平哪些反向持仓。「保证金不够」指按整笔开仓估的保证金超过 `margin_budget`，或估不出来：

| `close_order` | 保证金不够 | 保证金够 |
|---------------|------------|----------|
| `0` | 先平昨、再平今 | 整笔开仓（锁仓） |
| `1` | 先平今、再平昨 | 整笔开仓（锁仓） |
| `2` | 先平昨、再平今 | 本合约今天还没开过仓才平昨，否则整笔开仓 |
| `3` | 先平今、再平昨 | 平今 |
| `10` | 不改方向，整笔开仓 | 同左 |

按顺序看可平的方向：有一个能平完整笔，整笔按它下，不拆；都平不完，按顺序把各方向平完，剩下的开仓，这就是反手拆单。各方向刚好平完时没有开仓段；一手都平不了时整笔开仓。例：多头昨仓 1、今仓 2，卖 5 手：

| `close_order` | 拆成 |
|---------------|------|
| `3` | 平今 2 + 开空 3 |
| `2`（今天没开过仓） | 平昨 1 + 开空 4 |
| `0`，保证金不够 | 平昨 1 + 平今 2 + 开空 2 |
| `0`，保证金够 | 不拆，开空 5（锁仓） |

风控口径：`max_size` 和保证金只按开仓段算，平仓段不加仓、不占保证金；`max_net_size` 按整笔算。

### 父单与子单

策略只看到一笔单，即父单：`submit_order()` 返回和回报里的 `local_id` 都是父单号。每段是一笔子单，有自己的系统订单号，各自进账本和订单流水、发 Td；账本的在途、持仓和保证金都按子单记。

```
[trade_server] order split ts_id=<父单> contract=… volume=-5 price=… direction=OPEN legs=CLOSE_TODAY:-2:<子单>,OPEN:-3:<子单>
[trade_server] split order done ts_id=<父单> contract=… status=FILLED filled=-5 canceled=0 avg_filled_px=…
```

子单回报由 Ts 汇总成父单回报：

| 字段 | 取值 |
|------|------|
| `filled_volume` / `cancel_volume` / `remain_volume` | 各子单累计量之和；剩余量按父单委托量算 |
| `volume` / `cancel` | 相对上一条父单回报的增量 |
| `avg_filled_px` | 各子单按成交量加权的均价 |
| `price` | 本次成交价；子单回报没带逐笔价时由该子单均价的变化反推 |
| `exchange_id` | 这条回报对应子单的交易所单号，各子单不同 |

| 状态 | 什么时候 |
|------|----------|
| `ACCEPT` | 第一笔子单确认时报一次，其他子单的确认不再重复报 |
| `PARTIAL` | 有成交或撤单增量、还有子单未结束 |
| `REJECT` | 子单全被拒且没有成交；`reason` 取第一笔被拒子单的 |
| `FILLED` | 子单全部结束且成交量等于委托量 |
| `CANCEL` | 子单全部结束、其余情况（包括部分子单被拒） |

部分子单被拒、其他子单还挂着时不单独报，被拒的量并进下一条父单回报的撤单量。

**撤单**：策略按父单号撤（`ABT_ORD`），Ts 撤掉所有还挂着的子单。已结束和撤单在途的子单跳过；还没拿到柜台单号的子单先挂起，确认后再撤。任一子单拒撤，父单报 `CANCEL_REJECTED`，累计量用已报给策略的值，策略可以再撤，只发给还挂着的子单。

**注意**：

- 反手一次报 2～3 笔单，撤单也按子单逐笔撤，留意交易所的报单、撤单次数限制。
- 子单分别成交：可能平仓段成交、开仓段撤单（或反过来），父单最后报 `CANCEL` 带部分成交，策略按成交量记仓位。
- `close_order` 为 `0` / `1` 且保证金够时照旧整笔开仓锁仓，不拆。
- `pending_requests()`、`unresolved_orders()`、`force_complete_order()` 和订单流水用子单号。进程重启后按子单逐笔接管，不再汇总成父单。

单测：[`tests/trade/order_split_test.cpp`](../tests/trade/order_split_test.cpp) — `./ut "[split]"`。

---

## 启动查询 `init_query`

真实 Td 构造 `mkt.Ts(td)` 时 Python 自动调用 `trade_server_init_query()`。C++ 实盘入口在启动策略前调用 `init_query()`。成功收到持仓快照之前，已发起初始化的 Trade Server 拒绝新增开仓。仿真入口跳过启动查询。

1. `init_query()` 重置持仓和资金快照的应用状态，发出 `QUE_ORD` kind=`POSITION`，等待持仓回报触发资金查询。
2. Td 回报 `POS_STS` → Ts `recv`：首次有效时若查询成功则 `ledger_->on_position`（**conf 已灌仓则跳过叠加**）；若 flag 仍为 true 则清 flag 并链式发 `QUE_ORD` kind=`CUSTOMERCAPITAL`
3. Td 回报 `CUSCAP_STS` → `ledger_->on_capital`（**`total_margin>0` 时 conf 为准**）

回报驱动串行，**无固定 sleep**。POS_STS 失败（`succeed=false`）仍链式发资金查询，但不调用 `on_position`，且**不占槽**（可重试）。各类型在**成功应用后**占槽；重复成功回报忽略。`reload_position()` 与再次 `init_query()` 重置占槽 flag。仿真 Td 通常无查询响应。

柜台支持见 [VENDOR_SDK.md § 查询](VENDOR_SDK.md#查询query_t与持仓--资金)。

### 盘中定时查资金对账

`risk.conf` 配了 `capital_check_seconds`（秒，大于 0）时，启动资金查询有应答之后，Ts 每隔这么久再发一次 `QUE_ORD` kind=`CUSTOMERCAPITAL`，应答交给 `order_ledger_t::check_capital` 与柜台对账。只打日志，不改预算、不拦单。

| 对账项 | 账本 | 柜台 | 超差时 |
|--------|------|------|--------|
| 占用保证金 | 持仓占用 + 在途开仓预占（`ledger_margin`） | `CurrMargin + FrozenMargin`（`ctp_margin`） | `margin_diff = ledger_margin − ctp_margin`；为负说明账本少算，Ts 可能放行柜台会拒的开仓 |
| 余量 | 预算 − 账本占用（`ledger_headroom`） | 可用资金（`available`） | 账本余量比柜台可用多，Ts 可能放行柜台会因资金不足拒掉的开仓 |

容差为 `capital_check_tolerance`（相对值，默认 0.05）× 对比金额，至少 1 元。成交回报和查询时点错开会造成一次性差额，所以**连续两次**超差才打 WARN，持续超差每次都打。

- 账本的保证金率来自 `risk.conf` 的 `margin`，CTP 按期货公司实际费率、昨仓按昨结算价算，费率不一致时会有稳定差额，先对照启动时的 `[margin] position … ctp_rate_by_money=…` 日志调整 `margin`。
- 同一账户里有不经过本 Ts 的交易（手工下单、其他程序）时，柜台占用会比账本多。
- 只有 CTP 柜台填 `CurrMargin`，其他柜台跳过保证金一项，只比余量。
- 查询失败（如撞上柜台查询流控）只打一条 WARN，等下一轮。启动资金查询失败时，第一次成功的定时查询会当作启动快照应用。
- 运行中 `reload_config()` 改了间隔立即按新值重排，改成 0 停止。

CTP 持仓回报的 `UseMargin` 按合约和多空方向汇总为持仓保证金期初值。开仓委托按委托价预占，成交部分将对应预占转入持仓保证金，撤销的余量释放预占。平仓成交按同侧持仓的平均每手保证金释放金额。每个合约取多空合并金额较大的一侧。持仓查询未返回已有仓位的有效保证金金额，或查询数量与配置持仓不匹配时，风控拒绝新增开仓。

手动：

```python
from ploutus import mkt
ts = mkt.Ts(td)
ts.reload_config()      # 重读 risk.conf
ts.reload_position()    # 重读 risk 中持仓字段
ts.log_position("rb1705")
ts.reset_margin(0)
```

---

## Python API（`mkt.Ts`）

| 方法 | C++ | 说明 |
|------|-----|------|
| `Ts(td, allow_close_today=True)` | `new_trade_server` + 可选 `init_query` | `td` 须为 `Td` / `SimTd` / `TdRander` 等 `Market` 子类 |
| `reload_config()` | `reload_config()` | 重载 `risk.conf` |
| `reload_position()` | `reload_position()` | 重载 risk 持仓 map |
| `log_position(contract)` | `print_positions` | 日志打印持仓 |
| `reset_margin(diff)` | `reset_margin` | 调整保证金预算（正数增加、负数减少） |

> 说明：`register_strategy` / `close_position` / `strategy_position` / `strategy_inflight_volume` 已于 2026-12-04 移除。策略账由策略本地 `position_monitor_t` 独立维护，不回头查询 Ts；一键平仓接口已撤销。

---

## 按单 receptor 路由

Ts **没有**按策略名的 receptor 名表——唯一路由机制是 `send(msg, receptor)`：

- `PLC_ORD` / `BAT_PLC_ORD` 在风控通过之后、`td_->send` 之前调用 `router_->add(id, receptor)`；拒单路径不登记 receptor。
- 后续所有 `ORD_STS` 按 `local_id` 查 `router_`，回到同一个 receptor。
- 路由表用 `weak_ptr` 持有 receptor，避免循环引用；`done` 回报后自动 erase。

单测：`trade_server_test.cpp` — `trade_server routes every order result to the send receptor`。

---

## 线程与并发

`trade_server_t` 当前是 **Actor / 单写者**：所有 public 入口只把「命令」投递到 `mailbox_` 后立即返回；唯一工作线程 `run()` 串行取出并执行，状态只在单线程内修改。因此无业务锁、无锁内回调、无 ABBA。

| 方向 | 调用方 | 说明 |
|------|--------|------|
| 上行 | 策略 `send(PLC_ORD / ABT_ORD / …)` | 拷贝 payload 后 post，工作线程内完成 `view → rules.check → ledger.place → router.add → td_->send` |
| 下行 | Td `recv(ORD_STS / POS_STS / …)` | 回报拷贝后投递。工作线程校验并落账，清理已结束的订单，再发布已确认回报。 |

实盘中策略线程和柜台回调线程都可以投递消息，串行点在工作线程。Td 可同步或异步回调逐单接收者。策略在回报回调里再次发单时，新请求进入同一个队列。

注意：已确认回报由 **Ts 工作线程**直接调用策略的 `recv(ORD_STS)`（`order_router_t::route` 解锁后回调），与 Ss 行情线程送来的 `PUB_MKT` 是两个线程。`regression_t` 用策略锁 `strategy_mutex_` 把两路入口串行化；接入 Ts 的其他接收者也要自行处理这一点，且在回调里不得同步等待 Ts（如 `wait_idle()`），否则会自锁。

### 同步等待（测试 / 关停）

- `wait_idle()` 阻塞至 Actor 静默：`mailbox_` 为空且无命令正在执行（`active_jobs_ == 0`）。
- 它覆盖工作线程执行期间**内嵌投递**的后续命令（例如批量发单中嵌套的 `PLC_ORD`），不是简单的 mailbox 尾部 barrier。
- 不等核对定时器：有待核对订单时，每 3 秒的查单任务在 `wait_idle()` 返回之后仍会投递。断言待核对相关的副作用时，测试要自己等到条件成立（见 `[reconcile]` 用例）。
- 不得在工作线程调用；误用会抛 `std::logic_error`。
- 单测在所有异步入口（`send` / `recv` / `init_query` / `reload_position` / `reset_margin` 等）后调用它，再断言副作用。

文档与头文件注释见 [`trade_server_t.h`](../src/core/trade/trade_server_t.h) 文件头与类注释。

---

## 与 `prc.Strategy` 组装

```python
import ploutus_env
ploutus_env.setup()
from ploutus import mkt, prc, conf, log

conf.add("signal", ploutus_env.config_path("signals.conf"))
conf.add("symbol", ploutus_env.config_path("symbol_list.conf"))
conf.add("strategy", ploutus_env.config_path("strategy_info.conf"))
conf.add("risk", ploutus_env.config_path("risk.conf"))

td = mkt.TdRander()                    # 或 mkt.Td(..., type=mkt.Td.CTP)
md = mkt.MdReplayer([ploutus_env.replay_file()])
ts = mkt.Ts(td)
ss = mkt.Ss(md, multithread=False)
strat = prc.Strategy("regression.smoke", "20161111", ts, ss)
strat.start()
md.run()
```

配置字段见 [CONFIG.md](CONFIG.md)。回放 + 因子见 [BACKTEST.md](BACKTEST.md)。

---

## 常见拒单原因（风控）

规则链任一规则失败即拒单，策略收到统一 `status=REJECT` / `done=true` / `reason!=NO_ERROR`，不转发柜台。规则顺序与常见原因：

| 规则 | reason | 检查 |
|------|--------|------|
| `price_limit_rule_t` | `EXCEED_PRICE_LIMIT` | 限价超出 `symbol_list.conf` 的 `max_price`/`min_price`；运行时可用 `update_price_limits(contract, max, min)` 覆盖 |
| `direction_rule_t` | `POSITION_MISMATCH` | 显式平今、平昨校验对应可平量；`CLOSE` 昨仓、今仓都平不完整笔时拆成两段，合起来也不够才拒。开仓单按 `close_order` 先平反向持仓，见 [§开平方向与反手拆单](#开平方向与反手拆单) |
| `max_size_rule_t` | `EXCEED_MAX_POS` | 开仓检查单侧手数（拆单只算开仓段），净仓上限按整笔、各侧分别先成交的情形检查。 |
| `margin_rule_t` | `EXCEED_MARGIN` | `total_margin`（总预算）、`margin` map；拆单只算开仓段 |
| `self_trade_rule_t` | `EXCEED_MAX_POS` | 自成交检查 |

每次拒单打一行 `[trade_server] order rejected reason=…`，带规则链定的方向和拆单段（`legs=`，`none` 表示没拆单），以及判断用到的账本数字（`margin_estimate`、`margin_budget`、`total_margin_cost`、`margin_rate`、持仓、`max_size` 等）；`EXCEED_MARGIN` 估不出保证金时另带 `hint=` 说明原因。

详见 [CONFIG.md](CONFIG.md) 与 [TROUBLESHOOTING.md](TROUBLESHOOTING.md)。

## 保证金与手续费日志

保证金由 Ts 账本记，手续费由各策略的 `position_monitor_t` 记，日志都是 INFO 级，金额保留两位小数：

```bash
grep '\[margin\]' trade.log        # Ts 账本：预算、预占、成交 / 撤单后的变化、启动快照
grep '\[commission\]' trade.log    # 策略：每笔成交的手续费、算式、累计
grep '\[limit\]' trade.log         # Ts 账本：加载 / 重载 risk.conf 后每个合约生效的持仓限额
grep '\[capital_check\]' trade.log # Ts 账本：盘中定时查资金，与柜台对账
```

| 日志 | 什么时候 | 看什么 |
|------|----------|--------|
| `[order_ledger][margin] budget source=… total_margin=…` | 加载 / 重载 `risk.conf` | `source=risk.conf` 表示用固定预算、不看柜台资金；`ctp_capital_snapshot` 表示等资金快照 |
| `[order_ledger][margin] rate contract=… rate=… multiplier=…` | 同上，每个配了 `margin` 的合约一行 | 账本用的保证金率和乘数 |
| `[order_ledger][margin] reserve ts_id=… order_margin=… contract_margin=a->b total_margin=x->y budget=…` | 开仓单通过风控 | `order_margin` = 手数绝对值 × 委托价 × `rate` × `multiplier`；同一合约多空取大，所以 `contract_margin` 不一定加满 `order_margin` |
| `[order_ledger][margin] update ts_id=… direction=… filled=… canceled=… long_margin=a->b short_margin=a->b contract_margin=a->b` | 每条带成交或撤单增量的回报 | 开仓成交按委托价记（与预占同口径）；平仓按剩余手数比例释放；撤单只退预占 |
| `[order_ledger][margin] position contract=… ctp_use_margin … rate=… ctp_rate_by_money=…` | 启动持仓快照，有持仓的合约 | 账本与 CTP 的数量、CTP 的 `UseMargin` 和保证金率；`risk.conf` 费率低于 CTP 时 WARN |
| `[order_ledger][margin] capital snapshot available=… ctp_curr_margin=… ctp_commission=… ledger_margin=… budget=…` | 启动资金快照 | `ctp_curr_margin` 应与 `ledger_margin` 一致；`ctp_commission` 是柜台当日累计手续费；固定预算超过 `available + ledger_margin` 时 WARN |
| `[order_handler:<策略>][commission] local_id=… filled=… price=… order_price=… commission=… formula=… theo_commission=… total_commission=…` | 策略每笔成交 | `formula` 是算式：按成交额为 `费率*手数*价格*乘数`，`fixed` 为 `费率*手数`；`theo_commission` 按 `order_price`（委托价）算，与 `commission` 的差就是这笔的滑点带来的手续费差；`total_commission` 是本策略本合约的累计 |
| `[order_ledger][limit] defaults default_max_size=… default_max_net_size=… default_close_order=0` | 加载 / 重载 `risk.conf` | 没按品种配的合约都用这组默认值 |
| `[order_ledger][limit] effective contract=… max_size=… max_net_size=… close_order=… from_default=…` | 同上，每个按品种配过（本次或上次）或账本里有记录的合约一行 | 风控实际用的值；`from_default` 列出用默认值的项，`none` 表示三项都来自按品种配置 |
| `[order_ledger][limit] changed contract=… field=… from=… to=…`（`default changed field=…` 同理） | 重载后值有变化 | 改了哪项、前后值 |
| WARN `[order_ledger][limit] conf entry removed, default applies contract=… field=… from=… to=…` | 重载时按品种配置被删、值随之变了 | 重载按 `risk.conf` 整表重建，删掉的条目回到默认值，与用同一份文件重启的结果一致；默认值比原配置宽松时限额会立刻放宽 |
| `[order_ledger][capital_check] config interval_seconds=… tolerance=…` | 加载 / 重载 `risk.conf` | 盘中查资金的间隔（0 为不查）和容差 |
| `[order_ledger][capital_check] available=… ctp_margin=… ledger_margin=… margin_diff=… budget=… ledger_headroom=… ctp_commission=… ctp_commission_delta=…` | 每次盘中资金查询应答 | 两项对账的原始数；`ctp_commission_delta` 是距上次查询柜台新增的手续费，可与这段时间各策略 `[commission]` 的 `commission` 之和对照 |
| WARN `[order_ledger][capital_check] ledger margin differs from ctp … diff=… tolerance=… checks=…` | 占用保证金连续两次超差 | `checks` 是连续超差次数；处理见上文「盘中定时查资金对账」 |
| WARN `[order_ledger][capital_check] ledger headroom exceeds ctp available … checks=…` | 账本余量连续两次超过柜台可用 | 预算偏大或账户有亏损 / 出金；调小 `total_margin`，或用 `reset_margin` 调预算 |

`ctp_curr_margin`、`ctp_commission` 只有 CTP 柜台会填（`query_customercapital_t` 的 `currMargin` / `commission`），其他柜台显示 `nan`。策略的累计手续费在进程重启后从 0 开始，和 `ctp_commission` 对账时要把重启前的日志加上。

---

## `self_trader_t` 与 Ts 边界

[`self_trader_t`](../src/core/trade/self_trader_t.cpp) 用于自成交压测/探针，**不**走 Ts 完整风控链：

| 阶段 | 行为 |
|------|------|
| 本地 waiting | `PLC_ORD` 在 `self_trader_t` 内合成 `ORD_STS/NEW`，**不**调用 `ts_->send` |
| 转发 Ts | 每笔转发订单携带独立的回报接收者，将首条 Ts 回报与本地订单号关联。 |
| 撤单 | 待本地撮合的单直接撤销。已转发但尚未获得 Ts 单号的单，等首条有效回报后再发送撤单。已有 Ts 单号时直接转发。 |

自成交规则仍作用于**经 Ts 转发**的挂单；本地 waiting 占位由 `self_trader_t` 自行维护。单测：`[selftrade]`（[`self_trader_test.cpp`](../tests/trade/self_trader_test.cpp)）。

---

## 未实现 / 规划

| 项 | 说明 |
|----|------|
| **`SUB_STR` / `ACK_STR`** | [`msg_t.h`](../src/core/protobuf/msg_t.h) 已预留 `0x300x`，Ts **未**实现字符串通道 |
| **FIX `broker_t`** | 并行 WIP 路径，默认构建未编入 `ploutus_core` |

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **因子 → 发单细节** | [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) |
| **全链路阶段 5–6** | [E2E_PIPELINE.md](E2E_PIPELINE.md) |
| **Protobuf 消息** | [PROTOBUF.md](PROTOBUF.md) |
| **风控配置** | [CONFIG.md](CONFIG.md) |
| **策略发单** | [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) |
| **单测** | [tests/README.md](../tests/README.md) |
| **示例** | [src/examples/README.md](../src/examples/README.md) |
| **排错（拒单）** | [TROUBLESHOOTING.md](TROUBLESHOOTING.md) |
| **文档总索引** | [docs/README.md](README.md) |
