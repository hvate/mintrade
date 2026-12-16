# Trade Server（`trade_server_t` / `mkt.Ts`）

> **权威范围**：Trade Server 下单/撤单链、`local_id` 映射、风控与查询。全链路阶段见 [E2E_PIPELINE.md](E2E_PIPELINE.md)；因子→发单细节见 [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)；Ts 在整个系统里的位置（账户交易核心）见 [ARCHITECTURE.md](ARCHITECTURE.md)。

**Trade Server（Ts）** 是策略与 **Trader（Td）** 之间的中间层：分配策略 **local_id**、执行风控规则链、维护唯一账本、路由回报、转发查询。C++：[`trade_server_t.cpp`](../src/core/trade/server/trade_server_t.cpp)；Python：`mkt.Ts(td)`。

---

## 在链路中的位置

```mermaid
flowchart LR
    Strat["Strategy / PricerX\nregression_t"]
    Ts["trade_server_t\nmkt.Ts"]
    Td["td_exchange_t\nmkt.Td / TdRander"]
    Strat -->|"PLC_ORD / ABT_ORD"| Ts
    Ts -->|"PLC_ORD / ABT_ORD / QUE_ORD"| Td
    Td -->|"ORD_STS / POS_STS / CUSCAP_STS / TD_SESSION"| Ts
    Ts -->|"ORD_STS / TD_SESSION"| Strat
```

---

## 内部组件

| 组件 | 文件 | 职责 |
|------|------|------|
| `rule_chain_t` | `risk/order_rules_t.*` | 准入规则链：价格限制 → 开平方向和可平量 → 持仓上限 → 保证金 → 自成交 |
| `account_guard_t` | `risk/account_guard_t.*` | 账户级关卡：按合约的报单 / 撤单笔数、当日亏损熔断、停止交易，见 [§账户级关卡](#账户级关卡) |
| `order_ledger_t` | `ledger/order_ledger_t.*` | **唯一权威账本**：在途单、Td 单号映射、下单方编号、外部挂单簿、限额与涨跌停；对外一把锁，持仓和保证金交给下面两块 |
| `position_book_t` | `ledger/position_book_t.*` | 持仓（Position Manager）：今昨仓、在途开平、按 owner 的策略持仓、柜台持仓汇总、盘中持仓对账。不带锁，在账本锁里调用 |
| `margin_book_t` | `ledger/margin_book_t.*` | 保证金（Margin Manager）：预算、保证金率、合约 / 账户占用计算、资金快照、盘中资金对账。不带锁，在账本锁里调用 |
| `order_manager_t` | `order/order_manager_t.*` | Ts 侧订单生命周期表：在管订单（撤单挂起 / 在途、下单会话、流水绑定、所属父单）、反手拆单父单、发送结果未知的请求、待核对订单与查单轮询游标。只管状态转移，发单、落账、记流水、告警由 Ts 按它的结果做；只在工作线程上用，不加锁 |
| `order_router_t` | `order/order_router_t.*` | `local_id → receptor` 回报路由（weak_ptr 表 + 锁外回调） |
| `split_order_t` | `order/split_order_t.*` | 反手拆单的父单：各段子单的回报合成一笔父单回报 |
| `order_journal_t` | `order/order_journal_t.*` | 订单流水：重启接管旧单，恢复本交易日的报单 / 撤单笔数 |
| `runtime::actor_t` | [`runtime/actor_t.*`](../src/core/runtime/actor_t.h) | 单工作线程执行器：命令队列（双缓冲批处理）+ 命名定时任务（持仓快照重查、盘中资金 / 持仓对账、待核对查单）；FAST 模式的延迟下单也用它 |
| `monitor::alert_center_t` | [`monitor/alert_center_t.*`](../src/core/monitor/alert_center_t.h) | 告警出口：断线、停止交易、对账不一致等报到这里，见 [§告警](#告警) |

`src/core/trade/` 按职责分子目录（`server/`、`ledger/`、`risk/`、`order/`、`self_trade/`，见 [trade/README.md](../src/core/trade/README.md)），上表文件路径相对它。`trade_server_t` 自身在 `server/` 下按职责分文件：

| 文件 | 内容 |
|------|------|
| `trade_server_t.cpp` | 构造、下单撤单、回报处理、准入（规则链 → 柜台连接 → 账户关卡） |
| `trade_server_snapshot.cpp` | 启动持仓 / 资金 / 挂单快照，盘中资金 / 持仓对账，账户状态视图 |
| `trade_server_recovery.cpp` | 订单流水、重启接管旧单 |
| `trade_server_split.cpp` | 反手拆单的下单、撤单、回报合成 |
| `trade_server_reconcile.cpp` | 发单结果未知、终态回报对不上的订单的核对，人工结单 |
| `trade_server_guard.cpp` | 停止 / 恢复交易、撤全部挂单，告警出口（`set_alert_source` / `alert`） |
| `trade_server_session.cpp` | 柜台连接状态 |

构造按上述顺序注册 5 条规则。`allow_close_today` 传入账本，决定平今是否计入可用持仓。

**风控配置注入**：账本和规则链只认 `risk_config_t`（[`risk_config_t.h`](../src/core/trade/risk/risk_config_t.h)，`risk.conf` 的解析结果），不读全局配置。

- `new_trade_server(td)` 用全局配置（`conf` 的 `risk` 和 `symbol`），单账户进程用这个。
- `new_trade_server_with_config(td, source)` 用调用方给的来源。一个进程跑多个账户时每个 Ts 各给一份，如 `[path] { return risk_config_t::from_file(path); }`。
- 来源在构造时取一次，`reload_config()` / `reload_position()` 时再取；`reload_config(config)` 直接换成给定配置。

一次下单在 Trade Server 工作线程上的执行顺序：

```
ledger_->view(contract) → rules_.check(context) → 柜台已登录？ → guard_.check(...)
  → ledger_->place(id, decision, ...) → 预取柜台单号（Td 支持时）→ journal place → guard_.count_order
  → router_->add(id, receptor) → td_adapter_->send(msg, td_order_receptor)
```

**发单前取柜台单号**：Td 实现 `order_ref_source_i`（目前是 CTP）时，Ts 在写流水前先 `reserve_order_ref` 取下一个 OrderRef 和登录会话，绑进账本，写进 `place_order_t.td_ref` 发给 Td；流水的 `place` 行带上 `td_id=… session=…`，只落盘一次。Td 的 NEW 回报到了不用再补写 `bind` 行、再 `fdatasync` 一次，Ts 工作线程每笔单少一次落盘。另一个好处：发出后、NEW 回报处理前进程崩了，流水里也有单号和会话，重启后能在柜台查到这笔单接管，不会当成柜台没收到。不支持预取的柜台照旧：`place` 行不带单号，NEW 回报带来单号后写 `bind` 行。读回时两种写法都认。

预取到发出之间如果有别的发单方先发了更大的 OrderRef，或者柜台重新登录换了会话，CTP 适配器不发这笔单，本地回 `REJECT`（日志 `reserved order_ref=… out of order`）：CTP 要求同一会话内 OrderRef 递增，发出去也会被拒。实盘只有 Ts 一个发单方，正常不会出现。策略自己带来的 `td_ref` 不算数，Ts 会清掉。

风控拒单不进账本、不登记 receptor、不转发 Td，策略立即收到 `ORD_STS/REJECT`。规则链给出多段（反手拆单）时，每段作为一笔子单各自进账本、发 Td，回报汇总成一笔发给策略，见 [§开平方向与反手拆单](#开平方向与反手拆单)。

---

## `send`：策略 → Ts → Td

所有 public 入口只把命令投递到 `actor_t` 后立即返回，由唯一工作线程串行执行（见 §线程与并发）。

| 入站 `msg_t` | 行为 |
|--------------|------|
| **`PLC_ORD`** | 分配系统订单号，风控通过后登记在途和回报路由。Td 持有逐单回报接收者。 |
| **`BAT_PLC_ORD`** | 保留批量入口，按原顺序逐笔分配订单号、风控和转发。 |
| **`ABT_ORD`** | 校验下单者与系统订单号。柜台撤单标识齐全后发送一次，收到明确撤单拒绝后允许重试。其他策略、未知或已结束的订单向请求方返回本地 `REJECT`。 |
| **`EXT_ABT`** | 按 `exchange_id` 外部撤单；**不**查映射表，原样转发 Td；**`receptor` 透传**（调用方 receptor，非 Ts）。未知交易所单号时 Td 记入 `ext2receptor_`，回报可**绕过** Ts |
| **`QUE_ORD`** | 查询请求 **透传** Td（`QueryDumper`、手工查询） |

日志前缀：`[trade_server]`；构造时给了账户名（`new_trade_server(td, true, "account_a")`、`new_trade_server_with_config(td, source, true, "account_a")`，`demo_ctp_live` 用 `ctp_config.json` 里的账户名）时是 `[trade_server:account_a]`，账本和账户关卡同样是 `[order_ledger:account_a]`、`[account_guard:account_a]`，告警来源为 `ts:account_a`。下文日志表里统一写不带账户名的形式。

---

## `recv`：Td → Ts → 策略

| 入站 `msg_t` | 行为 |
|--------------|------|
| **`ORD_STS`** | 逐单回报接收者携带系统订单号。首条含 Td 单号的回报可建立映射。重复确认同一映射有效，编号冲突拒绝处理。策略收到 `apply_report` 的结果，`local_id` 是系统订单号，`volume` 和 `cancel` 是本次实际增量。 |
| **`POS_STS`** | 首次成功回报通过 `ledger_->on_position` 应用，标记 `position_snapshot_applied_`。启动查询随后请求资金快照。查询失败可重试，重复成功回报忽略。 |
| **`CUSCAP_STS`** | 首次成功回报通过 `ledger_->on_capital` 应用，标记 `capital_snapshot_applied_`。配置了正值 `total_margin` 时继续使用该预算。之后的成功回报（盘中定时查资金）只做对账（`order_ledger_t::check_capital`），不改预算。每次成功回报都算当日盈亏，供亏损熔断（[§账户级关卡](#账户级关卡)）。 |
| **`TD_SESSION`** | 柜台连接状态，见 [§柜台连接状态](#柜台连接状态)。 |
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

`risk.conf` 配了 `capital_check_seconds`（秒，大于 0）时，启动资金查询有应答之后，Ts 每隔这么久再发一次 `QUE_ORD` kind=`CUSTOMERCAPITAL`，应答交给 `order_ledger_t::check_capital`（`margin_book_t`）与柜台对账。只打日志和告警，不改预算、不拦单。

| 对账项 | 账本 | 柜台 | 超差时 |
|--------|------|------|--------|
| 占用保证金 | 持仓占用 + 在途开仓预占（`ledger_margin`） | `CurrMargin + FrozenMargin`（`ctp_margin`） | `margin_diff = ledger_margin − ctp_margin`；为负说明账本少算，Ts 可能放行柜台会拒的开仓 |
| 余量 | 预算 − 账本占用（`ledger_headroom`） | 可用资金（`available`） | 账本余量比柜台可用多，Ts 可能放行柜台会因资金不足拒掉的开仓 |

容差为 `capital_check_tolerance`（相对值，默认 0.05）× 对比金额，至少 1 元。成交回报和查询时点错开会造成一次性差额，所以**连续两次**超差才打 WARN，持续超差每次都打。同时报一次告警 `margin_mismatch` / `headroom_shortfall`（warning），持续超差期间不再重复报，恢复后报 `margin_mismatch_cleared` / `headroom_shortfall_cleared`（info）。

- 账本的保证金率来自 `risk.conf` 的 `margin`，CTP 按期货公司实际费率、昨仓按昨结算价算，费率不一致时会有稳定差额，先对照启动时的 `[margin] position … ctp_rate_by_money=…` 日志调整 `margin`。
- 同一账户里有不经过本 Ts 的交易（手工下单、其他程序）时，柜台占用会比账本多。
- 只有 CTP 柜台填 `CurrMargin`，其他柜台跳过保证金一项，只比余量。
- 查询失败（如撞上柜台查询流控）只打一条 WARN，等下一轮。启动资金查询失败时，第一次成功的定时查询会当作启动快照应用。
- 运行中 `reload_config()` 改了间隔立即按新值重排，改成 0 停止。

### 盘中定时查持仓对账

`risk.conf` 配了 `position_check_seconds`（秒，大于 0）时，启动持仓快照用上之后，Ts 每隔这么久再发一次 `QUE_ORD` kind=`POSITION`。第一次多等半个间隔，和紧跟在持仓快照后面的资金查询错开（CTP 查询每秒一笔的流控）。应答交给 `order_ledger_t::check_positions`（`position_book_t::check`），按合约比数量，只打日志和告警，不改账本：

- 比的是每个合约的**多头**（今 + 昨）和**空头**（今 + 昨）手数，账本或柜台任一方有持仓的合约都比。每个合约打一行 INFO `[order_ledger][position_check] contract=… ledger_long=… ledger_short=… counter_long=… counter_short=… match=…`。
- 成交回报还没到、查询已经算进去时会有一次性差额，所以同一合约**连续两次**对不上才算不一致：打 WARN，报一次告警 `position_mismatch`（critical，列出对不上的合约），之后全部对上时报 `position_mismatch_cleared`（info）。
- 对不上的常见原因：同一账户里有不经过本 Ts 的交易（手工下单、其他程序）、`risk.conf` 配了启动持仓（数量来自配置）、成交回报丢失。账本不会自动改成柜台的数量，确认后用 `reload_position()` 或重启接管。
- 查询失败打一条 WARN，等下一轮。`reload_config()` 改了间隔按新值重排，改成 0 停止。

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

## 账户级关卡

规则链按单笔订单检查，账户级关卡（[`account_guard_t`](../src/core/trade/risk/account_guard_t.h)）按整个账户拦截，在规则链通过、柜台已登录之后检查：

| 检查 | 配置（`risk.conf`） | 拒单 reason | 说明 |
|------|---------------------|-------------|------|
| 停止交易 | — | `TRADING_HALTED` | 停止期间只接受不含开仓量的单（纯平仓）；反手拆单有开仓段也拒 |
| 报单笔数 | `max_orders`（按品种）/ `default_max_orders` | `EXCEED_ORDER_LIMIT` | 该合约本交易日 Ts 发往柜台的笔数，反手拆单每段算一笔；加上这一笔（的段数）超过上限就拒，平仓单也算 |
| 撤单笔数 | `max_cancels`（按品种）/ `default_max_cancels` | `EXCEED_CANCEL_LIMIT` | 该合约本交易日 Ts 发往柜台的撤单笔数（含拆单子单、接管旧单的撤单）达到上限后拒新单；**撤单本身不拦**，免得挂单撤不下来 |
| 当日亏损 | `max_daily_loss` | 触发停止交易 | 见下 |

0 或不写为不限。上限按交易所报撤单监管阈值留余量配置。Ts 只数自己发出的报单和撤单，同一账户里其他终端的不算。

**计数在重启后接着算**：订单流水里每笔报单有 `place` 行，撤单发往柜台前写一行 `cancel ts_id=…`，`open_journal` 读回时按合约恢复笔数。流水每个账户每个交易日一个文件，计数也就按交易日。没开流水的进程重启后从 0 计。

**流水按柜台交易日命名**：`open_daily_journal(dir, account, wait)` 等 Td 登录推来交易日（`td_session_t.trading_day`，CTP 的 `TradingDay`，夜盘属于下一个交易日，周五夜盘是下周一），打开 `dir/orders_<account>_<交易日>.log`，读回规则同 `open_journal`；最多等 `wait`，等不到（没登录上，或柜台不推交易日）返回空串。`td_trading_day()` 返回柜台最近一次登录给的交易日。进程跨交易日运行时，柜台换交易日、重新登录推来新的交易日，Ts 就换到新交易日的文件：报单 / 撤单笔数换成新文件里的（通常为 0），当日盈亏等下一次资金回报重算，**停止交易状态不变**（熔断后仍要人工 `resume_trading`）；前一交易日还没结束的单，之后的回报记进新文件，没有 `place` 行，不算新交易日的笔数。新文件打不开时打 ERROR、继续写旧文件，笔数照样清零。用 `open_journal(path)` 指定文件的，换交易日时不换文件，只清笔数。这依赖柜台在换交易日时断开重登（CTP 生产环境如此；SimNow 7x24 环境不一定）。`cancel` 行只 `fflush` 不 `fdatasync`，整机掉电可能少记几笔。

**当日亏损熔断**：每次成功的资金回报（启动资金查询和 `capital_check_seconds` 的定时查询）算当日盈亏 = 平仓盈亏 + 持仓盈亏 − 手续费（CTP `CloseProfit + PositionProfit − Commission`，逐日盯市口径）。亏损达到 `max_daily_loss` 时停止交易，效果同 `halt_trading`。检查频率就是资金查询间隔，配 `max_daily_loss` 时要同时配 `capital_check_seconds`。柜台不报平仓 / 持仓盈亏时（目前只有 CTP 报）不查，打一次 WARN。

**停止交易**（C++ 与 Python `mkt.Ts` 同名方法）：

- `halt_trading(reason)`：撤掉 Ts 的所有挂单（含拆单子单、接管的旧单；还没 ACCEPT 的等 ACCEPT 到了再撤），之后只接受纯平仓。已在停止状态时再调一次只会再撤一遍挂单，原因不变。
- `resume_trading()`：恢复。亏损熔断后要恢复，先在 `risk.conf` 调大 `max_daily_loss` 并 `reload_config()`，否则下一次资金查询会再次停止。
- `account_status()`：是否停止及原因、最近一次算出的当日盈亏、按合约的报单 / 撤单笔数。Python 返回 dict：`halted`、`halt_reason`、`daily_pnl`（柜台不报盈亏时为 `None`）、`counters`（合约 → `{"orders", "cancels"}`）。

`halt_trading` / `resume_trading` 投递到 Ts 工作线程异步执行，返回时撤单可能还没发出；之后的 `account_status()` 排在它后面，看到的已是新状态。

| 日志 | 含义 |
|------|------|
| WARN `[trade_server] order rejected by account guard reason=… orders=… cancels=… halt_reason=… suppressed=…` | 关卡拒单，带该合约已用的笔数；同一合约同一原因 10 秒内只打一条，`suppressed` 是上一条之后压掉的条数 |
| ERROR `[account_guard] cancel count reached limit, new orders on this contract are rejected contract=… cancels=… max_cancels=…` | 撤单笔数刚到上限 |
| ERROR `[trade_server] trading halted, only close orders are accepted until resume_trading cancels_sent=… cancels_deferred=… reason=…` | 停止交易；亏损熔断的原因是 `daily loss limit reached pnl=… max_daily_loss=…` |
| WARN `[trade_server] trading resumed halt_reason=…` | 恢复交易 |
| WARN `[account_guard] max_daily_loss is set but the Td does not report close/position profit …` | 柜台不报盈亏，亏损熔断不生效 |

单测：[`account_guard_test.cpp`](../tests/trade/account_guard_test.cpp) — `./ut "[account_guard]"`。

---

## 柜台连接状态

柜台实现 `td_session_source_i`（[`td_session_source_i.h`](../src/core/interface/td_session_source_i.h)，CTP、REM、USTP、XTP 的对外类都实现了）时，连上前置、登录成功 / 失败、断线时推一条 `TD_SESSION`（`td_session_t`：`DISCONNECTED` / `CONNECTED` / `LOGGED_IN` / `LOGIN_FAILED`）。这几条都由 FTDC 交易模板（`td_exchange_imp_t`）推送；CTP 看穿式认证失败由适配器报给模板。CTP / USTP 的 API 断线后自动重连，模板在 `OnFrontConnected` 里重新登录；XTP 的 API 不自动重连（SDK 文档明确），由 FTDC 交易模板的重连线程重新登录（间隔 1 秒起翻倍、最多 30 秒，直到登录成功或关停）。REM 适配器还没有接入重连（实盘只用 CTP，暂缓），断线后 Ts 会一直拒新单，需要重启。断线时还在等应答的查询按失败交付：启动持仓 / 挂单快照按失败重试，盘中资金核对等下一轮。Ts 登记时柜台已有状态的，立即推一次当前状态。柜台不实现这个接口时 Ts 一直按已登录处理，和以前一样。

| 状态变化 | Ts 的处理 |
|----------|-----------|
| 变成非 `LOGGED_IN` | ERROR `[trade_server] Td not logged in, new orders rejected until login state=… code=…`。新单拒 `TD_DISCONNECTED`（规则链之后、账户关卡之前）。撤单照常发给柜台，发送失败的走上面「发送异常后的对账」 |
| `LOGGED_IN` 带来的交易日和上次不同 | WARN `[trade_server] trading day changed <旧> -> <新> live_orders=… halted=…`，再 INFO `[trade_server] journal opened path=… recover=false`。换交易日的处理见上面「流水按柜台交易日命名」；第一次登录只记下交易日 |
| 重新 `LOGGED_IN` | WARN `[trade_server] Td logged in, new orders accepted again`。CTP 私有流按断点续传（RESUME）订阅，断线期间的回报重连后会补推；Ts 仍把在挂的单（接管的旧单除外）都放进待核对表兜底（`pending_requests()` 里是 `place`），每 3 秒一笔向柜台查一遍，柜台应答的回报到了就离开。启动资金查询有过应答的，再查一次资金（对账和亏损熔断都看它） |

同一状态重复推送只处理一次。状态变化转发给下过单或认领过旧单的策略接收方。

- `order_handler_t` 收到非 `LOGGED_IN` 的 `TD_SESSION`，或者还没收到过状态时收到 `TD_DISCONNECTED` 拒单，就暂停下单：`place_limit_order` 直接丢弃、理论持仓不动，每次断线打一条 WARN。收到 `LOGGED_IN` 后恢复，策略下一次计算重新发单。
- Python 桥接（`callback_trader_t` / `callback_pricer_t`）把 `TD_SESSION`（`0x1012`）序列化后交给 Python，`CallbackTrader` / `PricerX` 的 `recv` 收到 `td_session_t`。经 Ts 下过单的才会收到；Python 策略要自己决定断线期间是否暂停下单，不暂停的话新单会被拒 `TD_DISCONNECTED`。
- `td_console_t` 把状态打一条 WARN。

`td_session_state()` 返回 Ts 当前记录的状态（Python `mkt.Ts.td_session_state()` 返回 `Ts.TD_DISCONNECTED` / `TD_CONNECTED` / `TD_LOGGED_IN` / `TD_LOGIN_FAILED`，即 0～3）。单测：[`td_session_test.cpp`](../tests/trade/td_session_test.cpp) — `./ut "[td_session]"`；模板的断线推送 `./ut "[ftdc]"`；策略侧 `./ut "[order_handler][td_session]"`；Python 桥接 `./ut "[callback][td_session]"`。

---

## 账户状态视图

`account_state()`（C++）在 Ts 工作线程上把账户状态取齐后返回一份副本 [`account_state_t`](../src/core/trade/server/trade_server_t.h)，取的时候只占工作线程一个任务的时间：

| 字段 | 内容 |
|------|------|
| `source` / `trading_day` / `td_state` | 告警来源名、柜台交易日、柜台连接状态 |
| `guard` | 停止交易与原因、当日盈亏、各合约报单 / 撤单笔数（同 `account_status()`） |
| `ledger` | `ledger_state_t`：有持仓 / 在途 / 占用的合约（数量、在途、保证金）、预算、占用合计、在途订单数、外部挂单数 |
| `live_orders` / `pending_requests` / `unresolved_orders` / `adopted_orders` | Ts 在管的订单、结果未知的请求、待核对订单、接管的旧单 |
| `position_snapshot_ready` / `capital_snapshot_ready` | 启动快照是否已用上 |
| `margin_mismatch` / `headroom_shortfall` / `position_mismatch` | 对账告警当前是否在报警 |

不得在工作线程调用（抛 `std::logic_error`）。`demo_ctp_live` 每次打状态和退出前打印各账户的这份视图。

---

## 告警

Ts 把需要人处理的事件报到 [`monitor::alert_center_t`](../src/core/monitor/alert_center_t.h)，来源名默认 `ts`，`set_alert_source("ts:<账户名>")` 改掉（`open_daily_journal` 没设过时自动用 `ts:<account>`）。告警码：`td_disconnected` / `td_logged_in`、`trading_halted` / `trading_resumed`、`request_outcome_unknown`、`order_report_inconsistent` / `order_unresolved`、`margin_mismatch` / `headroom_shortfall` / `position_mismatch`（各带 `_cleared`）、`recovery_mismatch`、`journal_open_failed`。级别、触发条件和出口见 [src/core/monitor/README.md](../src/core/monitor/README.md)。

告警只在状态变化时报（断线那一刻、对账从对上变成对不上那一次），不在每笔单上报，不影响下单延迟。

---

## Python API（`mkt.Ts`）

| 方法 | C++ | 说明 |
|------|-----|------|
| `Ts(td, allow_close_today=True)` | `new_trade_server` + 可选 `init_query` | `td` 须为 `Td` / `SimTd` / `TdRander` 等 `Market` 子类 |
| `reload_config()` | `reload_config()` | 重载 `risk.conf` |
| `reload_position()` | `reload_position()` | 重载 risk 持仓 map |
| `log_position(contract)` | `print_positions` | 日志打印持仓 |
| `reset_margin(diff)` | `reset_margin` | 调整保证金预算（正数增加、负数减少） |
| `pending_requests()` | `pending_requests()` | 待柜台确认的请求：`{ts_id: "place" / "cancel"}` |
| `halt_trading(reason='')` | `halt_trading` | 停止交易：撤全部挂单，之后只接受纯平仓（见 [§账户级关卡](#账户级关卡)） |
| `resume_trading()` | `resume_trading` | 恢复交易 |
| `account_status()` | `account_status` | dict：`halted`、`halt_reason`、`daily_pnl`、`counters` |
| `td_session_state()` | `td_session_state` | 柜台连接状态，0～3，常量 `Ts.TD_LOGGED_IN` 等 |
| `wait_idle()` | `wait_idle` | 阻塞到队列里的单和回报处理完（回放跑完后、看汇总或关停前调用） |
| `shutdown()` | `shutdown` | 关停，见 [§关停](#关停)；和其它组件一起用时改用 `mkt.Engine` |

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

`trade_server_t` 当前是 **Actor / 单写者**：所有 public 入口只把「命令」投递到 `actor_t` 后立即返回；唯一工作线程串行执行命令和到期的定时任务（到期定时任务先于排队命令），状态只在单线程内修改。因此无业务锁、无锁内回调、无 ABBA。

命令队列是两个 `vector` 双缓冲：投递方持锁 `push_back`，工作线程一次加锁把整批换出来、放锁后逐个执行；只在工作线程睡着时唤醒它。稳态下队列本身不分配内存，工作线程忙时投递不发系统调用。

| 方向 | 调用方 | 说明 |
|------|--------|------|
| 上行 | 策略 `send(PLC_ORD / ABT_ORD / …)` | 拷贝 payload 后 post，工作线程内完成 `view → rules.check → ledger.place → router.add → td_->send` |
| 下行 | Td `recv(ORD_STS / POS_STS / …)` | 回报拷贝后投递。工作线程校验并落账，清理已结束的订单，再发布已确认回报。 |

实盘中策略线程和柜台回调线程都可以投递消息，串行点在工作线程。Td 可同步或异步回调逐单接收者。策略在回报回调里再次发单时，新请求进入同一个队列。

注意：已确认回报由 **Ts 工作线程**直接调用下单方接收者的 `recv(ORD_STS)`（`order_router_t::route` 解锁后回调）。

- `regression_t` 开了策略事件线程（默认，见 [ARCHITECTURE.md § 策略事件线程](ARCHITECTURE.md#策略事件线程)）时，登记给 Ts 的接收者是策略事件队列的回报口：Ts 线程上只做一次入队（拷贝回报），策略在自己的线程上处理，不拖住 Ts。
- 关掉事件线程时回报直接在 Ts 线程上进策略，和 Ss 行情线程送来的 `PUB_MKT` 是两个线程，`regression_t` 用策略锁 `strategy_mutex_` 串行化。
- 接入 Ts 的其他接收者要自行处理跨线程，且在回调里不得同步等待 Ts（如 `wait_idle()`），否则会自锁。

### 同步等待（测试 / 关停）

- `wait_idle()` 阻塞至 Actor 静默：命令队列为空且无命令正在执行。
- 它覆盖工作线程执行期间**内嵌投递**的后续命令（例如批量发单中嵌套的 `PLC_ORD`），不是简单的 mailbox 尾部 barrier。
- 不等核对定时器：有待核对订单时，每 3 秒的查单任务在 `wait_idle()` 返回之后仍会投递。断言待核对相关的副作用时，测试要自己等到条件成立（见 `[reconcile]` 用例）。
- 不得在工作线程调用；误用会抛 `std::logic_error`。
- 单测在所有异步入口（`send` / `recv` / `init_query` / `reload_position` / `reset_margin` 等）后调用它，再断言副作用。

### 关停

`shutdown()`（`i::lifecycle_i`）停掉 Ts 的工作线程：

- 之后的 `send` / `submit_order` 不再入队，下单记 ERROR `order dropped after shutdown` 并丢弃（`submit_order` 返回 0）；柜台回报也不再处理。
- 定时任务作废；已经排队的命令照样执行完，然后在调用线程上 join 工作线程。关停期间到达的回报不处理，要完整的汇总先 `wait_idle()`。
- 幂等；不得在工作线程上调用（如策略回报回调里），否则抛 `std::logic_error`，Ts 照常工作。
- 不平仓、不撤单。需要的话先 `halt_trading()` 并等撤单回报。

进程里有 Md / Ss / 策略时不要单独关 Ts：用运行时 [`engine_t`](../src/core/runtime/engine_t.h)（Python `mkt.Engine`）登记全部组件，由它按 **策略 → Md → Ss → Ts → Td** 依次关停，先切断新单的来源再停 Ts。不关停就让 `main` 返回时，Ts 工作线程可能还在处理排队的单，而进程已经在析构全局配置，会偶发段错误。

文档与头文件注释见 [`trade_server_t.h`](../src/core/trade/server/trade_server_t.h) 文件头与类注释。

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

engine = mkt.Engine()                  # 结束时按 策略 -> Md -> Ss -> Ts -> Td 关停
td = engine.add_td(mkt.TdRander())     # 或 mkt.Td(..., type=mkt.Td.CTP)
md = engine.add_md(mkt.MdReplayer([ploutus_env.replay_file()]))
ts = engine.add_ts(mkt.Ts(td))
ss = engine.add_ss(mkt.Ss(md, multithread=False))
strat = engine.add_strategy(prc.Strategy("regression.smoke", "20161111", ts, ss))
strat.start()
md.run()
ts.wait_idle()                         # 排队的单和回报处理完
engine.shutdown()                      # 忘了调时 atexit 兜底
```

配置字段见 [CONFIG.md](CONFIG.md)。回放 + 因子见 [BACKTEST.md](BACKTEST.md)。

---

## 常见拒单原因（风控）

规则链任一规则失败即拒单，策略收到统一 `status=REJECT` / `done=true` / `reason!=NO_ERROR`，不转发柜台。规则链通过后再查柜台连接和账户关卡。规则顺序与常见原因：

| 规则 | reason | 检查 |
|------|--------|------|
| `price_limit_rule_t` | `EXCEED_PRICE_LIMIT` | 价格无效，或超出当日涨跌停。涨跌停优先用行情给的（策略经 `PRC_LMT` 发来，或调 `update_price_limits(contract, max, min)`），`reload_config` 不清掉它；行情没给时用 `symbol_list.conf` 的 `max_price`/`min_price` |
| `direction_rule_t` | `POSITION_MISMATCH` | 显式平今、平昨校验对应可平量；`CLOSE` 昨仓、今仓都平不完整笔时拆成两段，合起来也不够才拒。开仓单按 `close_order` 先平反向持仓，见 [§开平方向与反手拆单](#开平方向与反手拆单) |
| `max_size_rule_t` | `EXCEED_MAX_POS` | 开仓检查单侧手数（拆单只算开仓段），净仓上限按整笔、各侧分别先成交的情形检查。 |
| `margin_rule_t` | `EXCEED_MARGIN` | `total_margin`（总预算）、`margin` map；拆单只算开仓段 |
| `self_trade_rule_t` | `SELF_TRADE` | 自成交检查 |
| 规则链之后 | `POSITION_NOT_READY` | 初始持仓快照未就绪，拒开仓 |
| 规则链之后 | `TD_DISCONNECTED` | 柜台未登录，见 [§柜台连接状态](#柜台连接状态) |
| 规则链之后 | `TRADING_HALTED` / `EXCEED_ORDER_LIMIT` / `EXCEED_CANCEL_LIMIT` | 账户级关卡，见 [§账户级关卡](#账户级关卡) |

拒单打一行 `[trade_server] order rejected reason=…`，带规则链定的方向和拆单段（`legs=`，`none` 表示没拆单），以及判断用到的账本数字（`margin_estimate`、`margin_budget`、`total_margin_cost`、`margin_rate`、持仓、`max_size` 等）；`EXCEED_MARGIN` 估不出保证金时另带 `hint=` 说明原因。策略被拒后常在下一个 tick 重发同样的单，所以准入拒单的日志（含上面账户关卡和 `Td not logged in` 两种）按（合约，原因）限频：10 秒内只打第一条，之后的下一条带 `suppressed=` 压掉的条数；拒单回报照常每笔发给策略。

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

[`self_trader_t`](../src/core/trade/self_trade/self_trader_t.cpp) 用于自成交压测/探针，**不**走 Ts 完整风控链：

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
| **Python 绑定** | `unresolved_orders` / `force_complete_order` / `account_state` / `set_alert_source` 只有 C++ |
| **REM 断线重连** | 断线后适配器不重新登录，Ts 一直按断线处理、拒新单，需要重启进程（实盘只用 CTP，暂缓） |

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **系统架构（线程、队列、组件对照）** | [ARCHITECTURE.md](ARCHITECTURE.md) |
| **监控与告警** | [src/core/monitor/README.md](../src/core/monitor/README.md) |
| **因子 → 发单细节** | [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) |
| **全链路阶段 5–6** | [E2E_PIPELINE.md](E2E_PIPELINE.md) |
| **Protobuf 消息** | [PROTOBUF.md](PROTOBUF.md) |
| **风控配置** | [CONFIG.md](CONFIG.md) |
| **策略发单** | [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) |
| **单测** | [tests/README.md](../tests/README.md) |
| **示例** | [src/examples/README.md](../src/examples/README.md) |
| **排错（拒单）** | [TROUBLESHOOTING.md](TROUBLESHOOTING.md) |
| **文档总索引** | [docs/README.md](README.md) |
