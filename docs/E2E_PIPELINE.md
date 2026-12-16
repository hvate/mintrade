# 全链路详解：从 CTP 行情到下单与仓位管理

> **权威范围**：ploutus **实盘 / 回放路径 A** 的端到端业务链路——CTP（或录播）行情接入 → K 线（策略侧）→ Signal Server 因子 → `regression_t` 策略决策 → `order_handler_t` 下单 → Trade Server → 订单/仓位管理。  
> **通信抽象**（`msg_t`、本地订阅）见 [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md)；**回测路径 B / bridge** 见 [BACKTEST.md](BACKTEST.md)。

---

## 导读：这条链路解决什么问题

如果你关心的是「**一条 tick 从柜台进来，最后怎么变成持仓变化**」，本页把整条链串起来。

ploutus 把量化交易拆成几层，每层只认 **`msg_t` 信封**（类型码 + 指向 Protobuf 的指针）和 **`sender_i::send` / `receptor_i::recv`** 回调：

| 你关心的问题 | 对应模块 | 一句话 |
|-------------|----------|--------|
| 柜台 tick 怎么进来？ | `md_exchange_t`（如 CTP） | SDK 回调 → `PUB_MKT` |
| K 线和因子是一回事吗？ | **不是** | K 线在策略/pricer 的 `update_bar_data`；因子在 Signal Server 的 `calc_t` |
| 因子怎么算、怎么给策略？ | `signal_server_t` | `signals.conf` → 算法 → `PUB_SIG`（本地订阅为空脉冲 + 读缓存） |
| 策略什么时候下单？ | `regression_t` | 按 `pricer_type` 把信号变成目标价/数量，调 `order_handler_t`；**价格/手数细节**见 [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) |
| 谁审核订单、谁记持仓？ | `trade_server_t` | `rule_chain_t`（5 条规则）+ `order_ledger_t`（唯一账本） |
| 回放和实盘差在哪？ | Md/Td 来源 | 录播用 `MdReplayer` + 仿真 Td；实盘用 CTP 等 |

**新人建议**：先通读本页总览图 → 按阶段 1–7 扫一遍 → 跑 [§相关 demo](#相关-demo-与命令) 里的一条命令 → 需要细节时再点文末专篇链接。

---

## 总览：主链 + K 线并行分支

```mermaid
flowchart TB
    subgraph vendor["数据源"]
        CTP["CTP / XTP / REM SDK"]
        Replay["MdReplayer 录播 *.new"]
        MW["ZMQ / AMQP 中继（可选）"]
    end

    subgraph md["阶段 1：行情接入 Md"]
        MdEx["md_exchange_t\nSUB_MKT / PUB_MKT"]
    end

    subgraph parallel["同一 tick 的两条并行消费"]
        direction TB
        subgraph ss_path["阶段 3：因子 Ss"]
            Ss["signal_server_t"]
            MR["map_reducer_t 按合约"]
            Calc["calc_t + algorithm/*"]
            Cacher["cacher_t + pinger_t\n(is_local)"]
        end
        subgraph bar_path["阶段 2：K 线（策略侧，非 Ss）"]
            BarFn["update_bar_data()\n或 volume_bar 逻辑"]
            BarData["bar_data_ / sample_signals_"]
        end
    end

    subgraph strat["阶段 4–5：策略与下单"]
        Reg["regression_t\npricer_type → *_md_logic"]
        SigW["update_signal 加权组合"]
        OH["order_handler_t\nPLC_ORD / ABT_ORD"]
    end

    subgraph ts_path["阶段 5–7：Trade Server"]
        Ts["trade_server_t"]
        Rules["rule_chain_t\n价格/手数/方向/保证金/自成交"]
        Ledger["order_ledger_t\n唯一账本 + id 映射"]
        Router["order_router_t\nlocal_id → receptor"]
        Td["td_exchange_t\n柜台 Td"]
    end

    CTP --> MdEx
    Replay --> MdEx
    MW --> MdEx

    MdEx -->|"PUB_MKT"| Ss
    Ss --> MR --> Calc --> Cacher
    Cacher -->|"PUB_SIG 空脉冲"| Reg

    MdEx -.->|"PUB_MKT 经 SUB_SYM 本地缓存"| Reg
    Reg --> BarFn --> BarData
    Reg --> SigW
    SigW --> Reg
    Reg --> OH
    OH -->|"PLC_ORD"| Ts
    Ts --> Rules --> Ledger --> Router
    Ts -->|"PLC_ORD"| Td
    Td -->|"ORD_STS"| Ts
    Ts -->|"ORD_STS"| OH
    OH --> Reg
```

图中 Ts 内部：`Rules`=`rule_chain_t`（5 条准入规则），`Ledger`=`order_ledger_t`（唯一权威账本），`Router`=`order_router_t`（回报路由）。

**要点**：

- 策略 **不直连 Md**；行情经 Signal Server 的 `SUB_SYM`（本地 `md_cacher_t`）进入策略。
- **K 线不在 Signal Server**；`BAR_INTERVAL`、`VOLUME_BAR`、`BAR_TOP` 等是 **`pricer_type` 下单逻辑**，在 `regression_t::*_logic.cpp` 里维护 bar 或 checkpoint。
- 下单路径：**策略 → order_handler → Trade Server → Td**；回报沿原路返回。

---

## 阶段 1：行情接入（CTP → Md）

### 1.1 角色与消息

| 组件 | 路径 | 职责 |
|------|------|------|
| CTP 适配器 | `src/adapters/ctp/md_exchange_t.cpp` | 封装 `CThostFtdcMdApi`，继承 FTDC 通用模板 `md_exchange_imp_t` |
| 通用 Exchange | `src/core/exchange/` | `md_exchange_t` 基类、录播 `md_replayer_t` |
| Python | `mkt.Md(type=mkt.Md.CTP, ...)` | ctypes 包装 C++ 对象 |

关键消息（类型码见 [`msg_t.h`](../src/core/protobuf/msg_t.h)）：

| 消息 | 方向 | 含义 |
|------|------|------|
| `SUB_MKT` (0x0000) | 订阅方 → Md | 订合约；payload 为 `subscription_t` |
| `ACK_MKT` (0x0001) | Md → 订阅方 | 订阅成功/失败 |
| `PUB_MKT` (0x0002) | Md → 订阅方 | 推送 tick；`buf` 指向 `market_data_t` |
| `UNS_MKT` / `AKU_MKT` | 退订及确认 | |

### 1.2 CTP 内部流程（简化）

1. **构造** `md_exchange_t(ip, broker, user, password, threads)` → 内部 `md_exchange_imp_t` 连 front、登录。
2. **订阅**：上层 `send(SUB_MKT, receptor)` → CTP `SubscribeMarketData`。
3. **推送**：`OnRtnDepthMarketData` → 字段映射为 `market_data_t`（五档、最新价、成交量、涨跌停等）→ 回调 `receptor->recv(PUB_MKT)`。

CTP 五档扩展在适配器里完成：

```20:52:src/adapters/ctp/md_exchange_t.cpp
            struct to_l5_market_data_t<CThostFtdcDepthMarketDataField> : public to_ex_market_data_t<CThostFtdcDepthMarketDataField>
            {
                void operator()(market_data_t& to, const CThostFtdcDepthMarketDataField& from, uint64_t nano_since_epoch)
                {
                    to_ex_market_data_t<CThostFtdcDepthMarketDataField>::operator()(to, from, nano_since_epoch);
                    auto bid2 = to.bid_size() > 1 ? to.mutable_bid(1) : to.add_bid();
                    // ... BidPrice2–5 / AskPrice2–5 ...
                }
            };
```

### 1.3 可选：ZMQ / AMQP 中继

实盘常见拓扑：**一台机器 CTP 直连 + `ZmqSvr` 发布**，其它进程用 **`ZmqMd`** 订阅（仍是 `md_exchange_t`，线上字节与直连一致）。详见 [ZMQ.md](ZMQ.md)、[AMQP.md](AMQP.md)。

### 1.4 配置与 demo

| 配置 | 用途 |
|------|------|
| `symbol_list.conf` | 合约代码、tick size、乘数等（Md 与 Ss 共用） |
| CTP 连接 JSON | 模板 [`config/ctp_config.example.json`](../config/ctp_config.example.json)（复制为本地 `config/ctp_config.json` 并 `chmod 600`，经 `PLOUTUS_CTP_CONFIG` 加载；已被 `.gitignore` 忽略） |

| Demo / 脚本 | 说明 |
|-------------|------|
| `src/examples/python/live/test_ctp.py` | Python CTP 行情 + TickDumper |
| `demo_ctp_live` | C++：`--connect` 连 SimNow，`--strategy` 跑 regression |
| `zmqsvr.py` / `zmqmd.py` | CTP → ZMQ 发布 / 订阅 |
| `MdReplayer` + `*.new` | 无柜台联调（与 CTP 后续链路相同） |

**Python 最小骨架**（实盘）：

```python
import ploutus_env; ploutus_env.setup()
from ploutus import mkt, conf

conf.add("symbol", ploutus_env.config_path("symbol_list.conf"))
md = mkt.Md(broker=..., user=..., password=..., ip=..., type=mkt.Md.CTP)
md.run()  # 阻塞，tick 经回调驱动
```

---

## 阶段 2：K 线（与 Signal Server 分离）

### 2.1 重要区分

| 概念 | 在哪里 | 触发方式 |
|------|--------|----------|
| **Signal Server 因子** | `calc_t` + `signals.conf` | 每个 tick 更新因子值 → `PUB_SIG` |
| **策略 K 线 / bar** | `regression_t::bar_data_` 或 checkpoint 样本 | `update_bar_data()` 或 `VOLUME_BAR` 成交量累计 |
| **落盘 bar** | `pricer::bar_t`（`bar_t.h`） | `TickDumper` / DB，非策略主链必需 |

**没有**独立的「K 线服务」或 bar-close 触发 Signal Server；两者 **并行消费同一 tick**。

### 2.2 时间 K 线：`update_bar_data`

实现于 [`utils.h`](../src/core/pricer/strategy/utils.h)：

```300:332:src/core/pricer/strategy/utils.h
            static inline bool update_bar_data(std::vector<bar_t> & bar_data,
                                               uint64_t stime,
                                               uint64_t bar_size,
                                               ploutus::types::market_data_t * md)
            {
                uint64_t md_time = ploutus::time::nano_in_day(uint64_t(md->timestamps.exchange));
                double lastprice = md->lastprice;
                uint64_t volume = md->volume;
                // ... 在当前 bar 的 [stime, etime) 内更新 OHLCV ...
                // md_time 超出当前 bar 右边界 → push 新 bar，返回 true
            }
```

| 参数 | 含义 |
|------|------|
| `stime` | 会话起点（如 09:00:00，环境变量 `PLOUTUS_BAR_SESSION_START`） |
| `bar_size` | bar 宽度（**秒**），策略 conf 里配置 |
| 返回值 `true` | 刚闭合上一根 bar 并开启新 bar |

**使用它的 `pricer_type`**：`BAR_TOP`（bar 闭合 + TOP 信号）、部分 demo 直接调用。

### 2.3 `BAR_INTERVAL`：不是传统 K 线平仓

`BAR_INTERVAL` **不用** `update_bar_data` 做 bar 闭合交易；它在 **`checkpoints`** 时间点做 checkpoint：

- 每个 tick 把组合信号样本记入 `sample_signals_`；
- 到达 checkpoint → `bar_interval_checkpoint_logic()` 统计 top 样本 → 决定开/平/反手；
- 常配合 `losswin_handler_t` 下 GFD 限价 + 止盈止损。

见 `modes/bar_interval_mode_t.cpp`。

### 2.4 `VOLUME_BAR`：成交量 bar

在 `volume_bar_md_logic()` 中：

- 记录 `md_->volume` 增量，达到 `volume_thresh` 视为一根 **成交量 bar** 完成；
- 再结合信号样本做决策（与 `BAR_INTERVAL` 类似用 `sample_signals_`）。

### 2.5 Demo：`demo_bar_factor`

**同一 tick 流**上并行演示：

- 直连 `SUB_MKT` → `update_bar_data()` 打印 OHLCV；
- 并行 `Ss` → `PUB_SIG` 打印 `rb_tv` / `rb_bv` 因子。

```bash
PLOUTUS_TRADING_DAY=20161111 \
./build/ploutus/demo_bar_factor
```

详见 [cpp/README.md § demo_bar_factor](../src/examples/cpp/README.md#demo--k-线--因子demo_bar_factor)。

---

## 阶段 3：因子 / 信号（Signal Server）

`signal_server_t` 按 `signals.conf` 与 `symbol_list.conf` 向 Md 发 `SUB_MKT`；每个因子名对应一个共享的 `calc_t`（[`algorithm/*`](../src/core/signal/algorithm/README.md)）；tick 经 `map_reducer_t` 分发后更新因子，就绪后 `PUB_SIG` 通知策略。策略默认 **本地订阅**（`is_local=true`）：因子写入 `cacher_t`，批次末 `pinger_t` 发空脉冲，策略从 `signals_` 指针读值——详见 [SENDER_RECEPTOR.md §本地 vs 远程](SENDER_RECEPTOR.md#本地-vs-远程订阅)。

**专篇**（配置字段、目录结构、七步示例、12 种 `var`）：[signal/README.md](../src/core/signal/README.md)、[algorithm/README.md](../src/core/signal/algorithm/README.md)。收到 `PUB_SIG` 后 `regression_t::update_signal` 按 `strategy_info.conf` 系数加权；**何时下单、价格与手数**见 [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)。

---

## 阶段 4：策略决策（`regression_t` / `pricer_type`）

`regression_t::recv` 按消息类型分支：`ACK_SIG`/`ACK_MKT` 完成订阅；`PUB_SIG` 调 `update_signal`；`PUB_MKT` 更新时段/盘口状态后交给本策略的交易模式（按 `pricer_type` 建的 `pricer_mode_t` 子类，见 [`modes/pricer_modes.h`](../src/core/pricer/strategy/modes/pricer_modes.h)）的 `on_market()`；`ORD_STS` 交给 `on_result()`。策略状态：`INIT` → `READY`（订阅 ACK）→ `TRADING`（`start()`）→ `STOPPED` / `PSEUDO_TRADING`；另有 `mkt_status`（涨跌停）与 `time_status`（交易时段）。

**专篇**（`pricer_type` 完整列表、`NEXT_TICK_MR` 阈值与 smoke 数字例、`exec_mode` 定价、手数）：[SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)、[pricer/strategy/README.md](../src/core/pricer/strategy/README.md)。

---

## 阶段 5：下单（order_handler → Trade Server → Td）

策略经 `order_handler_t` 构造 `PLC_ORD`（`smart_limit_order`、`gfd_limit_order` 等）发给 `trade_server_t`；Ts 分配 **策略 local_id**、过规则链 **`price_limit` → `direction` → `max_size` → `margin` → `self_trade`**，通过后 `ledger_->place` + `router_->add` 再转发 Td；`ORD_STS` 由账本改写 id 后沿 router 回到策略（Td id 在 `NEW` 时映射为策略 id）。风控拒单**不转发**柜台，策略立即收到 `ORD_STS`。

**专篇**（`exec_mode` 定价、smoke 数字例、local_id 映射、`init_query`）：[SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) §2–4、[TRADE_SERVER.md](TRADE_SERVER.md)。

---

## 阶段 6：订单账本（`order_ledger_t`）

> Trade Server 侧行为详见 [TRADE_SERVER.md](TRADE_SERVER.md)。

### 6.1 职责

`order_ledger_t` 是 Ts 的**唯一权威账本**（门面，一把锁），分三块：

| 部分 | 数据 | 含义 |
|------|------|------|
| `order_ledger_t` 本身 | `inflight_orders_` | 在途单：Ts 单号、Td 单号、owner、方向、原始手数、当前 `order_result_t` |
| | `ts_ids_by_td_id_` | Td 单号 → Ts 单号（反方向就是在途记录里的 `td_id`） |
| | `order_owners_` / `external_orders_` | 策略编号；不是本 Ts 下的盘口委托（自成交检查用） |
| `position_book_t positions_` | 合约持仓 | 今昨仓、多空、在途、占用保证金；柜台持仓快照；盘中持仓对账 |
| | 按策略持仓 | owner → 合约 → 当日持仓与均价（有独立测试，策略侧已不查询） |
| `margin_book_t margin_` | 预算、保证金率 | 按成交计保证金、资金对账（与柜台占用保证金 / 可用资金比） |

两块子账本自己不加锁，只在账本的锁里被调用；账本又只在 Ts 工作线程上改，见 [ARCHITECTURE.md](ARCHITECTURE.md)。

执行状态的唯一权威是 `inflight_order_t::result`（`order_result_t`）；早期散落的镜像字段（filled/cancel/done）已清理，均价 `last_known_avg_px` 只是粘性回退值。

### 6.2 状态流转（概念）

```mermaid
stateDiagram-v2
    [*] --> PendingNew: PLC_ORD 过规则链后入账
    PendingNew --> Accepted: ORD_STS ACCEPT
    Accepted --> Partial: 部分成交
    Partial --> Filled: 全部成交
    Accepted --> Canceled: 撤单
    Partial --> Canceled: 撤单
    Rejected --> [*]: 规则链拒绝（不入账）
    Filled --> [*]
    Canceled --> [*]
```

### 6.3 回报处理 `apply`

每次 `ORD_STS`（非 NEW）进入 `ledger_->apply`：

- 按累计 filled/cancel **差额**幂等更新（重复回报 delta=0，回退回报返回 false，Ts 不路由该回报）；
- 更新策略持仓均价（空仓新开 / 同向加仓 / 反向部分平 / 平完 / 反手五类分支）；
- `result.done()` 后，路由器移除回报接收者，账本通过 `remove_completed_order` 清理映射。

策略侧 `order_handler_t::recv(ORD_STS)` 再更新本地 `position_monitor_t`（theo/current 仓位）并 `chain_recv` 给 `regression_t`，由交易模式的 `on_result` 处理。

---

## 阶段 7：风控与双账本（`rule_chain_t` / `order_ledger_t`）

> `risk.conf` 字段与拒单码详见 [CONFIG.md](CONFIG.md)、[TRADE_SERVER.md](TRADE_SERVER.md)。

### 7.1 `risk.conf` 主要字段

| 字段 | 作用 |
|------|------|
| `total_margin` | **本系统允许使用的总保证金预算**（非柜台 Available） |
| `default_max_size` / `max_size` | 单合约最大持仓手数 |
| `default_max_net_size` / `max_net_size` | 最大净持仓 |
| `margin` | 每合约保证金率 |
| `close_order` | 平仓顺序偏好 |
| `max_price` / `min_price`（`symbol_list.conf`） | 涨跌停价格限制 |
| `long_yesterday` / `long_today` / `short_*` | 初始持仓（仿真/回放） |

加载：`order_ledger_t::reload_config()` / `reload_position()`；Ts 暴露同名 `reload_config()`、`log_position()`。

### 7.2 准入规则链 `rule_chain_t::check`

按注册顺序执行，任一失败即拒单（见 [`order_rules_t.cpp`](../src/core/trade/risk/order_rules_t.cpp)）：

| 顺序 | 规则 | 拒单码 |
|------|------|--------|
| 1 | `price_limit_rule_t` | `EXCEED_PRICE_LIMIT` |
| 2 | `direction_rule_t` | `POSITION_MISMATCH` |
| 3 | `max_size_rule_t` | `EXCEED_MAX_POS` |
| 4 | `margin_rule_t` | `EXCEED_MARGIN` |
| 5 | `self_trade_rule_t` | `SELF_TRADE` |

`decision_t` 同时携带方向决策和拆单段，经 `decision_state_t` 在规则间传递：`direction_rule_t` 先定方向（反手时拆成平仓段 + 开仓段），后面的持仓上限和保证金只按开仓段算，所以注册顺序不能换。拆单见 [TRADE_SERVER.md § 开平方向与反手拆单](TRADE_SERVER.md#开平方向与反手拆单)。

规则链通过后 Ts 再查三项：柜台未登录拒 `TD_DISCONNECTED`（[§柜台连接状态](TRADE_SERVER.md#柜台连接状态)）；账户级关卡拒 `TRADING_HALTED` / `EXCEED_ORDER_LIMIT` / `EXCEED_CANCEL_LIMIT`（[§账户级关卡](TRADE_SERVER.md#账户级关卡)）；初始持仓快照未就绪时拒开仓 `POSITION_NOT_READY`。

### 7.3 成交后更新账本 `apply`

按 `direction`（OPEN / CLOSE_TODAY / CLOSE_YESTERDAY）更新今昨仓与在途：

- `bought` / `shorten`（今仓）、`bought_yesterday` / `shorten_yesterday`
- `buying` / `shorting` / `selling` / `covering`（在途）
- 保证金占用按剩余敞口重算，平仓/撤单释放占用

### 7.4 拒单原因码

| `reject_reason_t` | 含义 | 常见原因 |
|-------------------|------|----------|
| `NO_ERROR` | 正常 | — |
| `EXCEED_PRICE_LIMIT` | 限价越界 | `symbol_list.conf` 的 `max_price`/`min_price` |
| `EXCEED_MAX_POS` | 超最大持仓 | `max_size` 为 0、port 未配、方向不匹配、自成交 |
| `EXCEED_MARGIN` | 保证金不足 | `total_margin` 过小 |

风控拒单：**不转发 Td**，策略立即收到 `ORD_STS`（`done=true`）。

### 7.5 策略侧 vs Ts 侧持仓（两份独立账本）

| 层次 | 组件 | 用途 |
|------|------|------|
| Trade Server | `order_ledger_t` | 真实风控、保证金、总仓、id 映射 |
| 策略 | `position_monitor_t` | 理论仓 `theo_position`、当前仓 `current_position`、PnL 估算 |

策略账为**本地权威**：靠 `PLC_ORD` 预扣 + `ORD_STS` 增量维护，**不回头查询 Ts**。这是明确的架构取舍——回报丢失会导致策略账漂移且无兜底对账；Ts 侧风控用总账，资金安全不受影响。

---

## 一条 tick 的完整时序

以下：**实盘 / 路径 A 回放**，本地订阅，`pricer_type=NEXT_TICK_MR`。

```mermaid
sequenceDiagram
    participant CTP as 柜台 SDK
    participant Md as md_exchange_t
    participant Ss as signal_server_t
    participant Calc as calc_t
    participant Ping as pinger_t
    participant Reg as regression_t
    participant OH as order_handler_t
    participant Ts as trade_server_t
    participant Ledger as order_ledger_t
    participant Td as td_exchange_t

    Note over Reg,Ss: 已 start()，SUB_SYM + SUB_SIG 完成

    CTP->>Md: DepthMarketData 回调
    Md->>Ss: recv PUB_MKT
    Ss->>Calc: map_reducer 分发
    Calc->>Calc: algorithm 更新 factor
    Calc->>Ping: cacher bingo
    Ping->>Reg: stop → recv PUB_SIG（空脉冲）
    Reg->>Reg: update_signal 加权

    Md->>Reg: md_cacher → recv PUB_MKT
    Reg->>Reg: update_time/mkt_status
    Reg->>Reg: take_md_logic → prepare_take_order
    Reg->>OH: smart_limit_order(vol)
    OH->>OH: position_monitor on_order_placed
    OH->>Ts: send PLC_ORD
    Ts->>Ts: rules_.check 规则链
    alt 拒单
        Ts->>OH: recv ORD_STS REJECT
    else 通过
        Ts->>Ledger: place + router.add
        Ts->>Td: PLC_ORD
        Td->>Ts: ORD_STS NEW（bind_order_ids，不上报）
        Td->>Ts: ORD_STS ACCEPT / FILLED
        Ts->>Ledger: apply 更新账本
        Ts->>OH: recv ORD_STS（策略 local_id）
        OH->>Reg: chain_recv → mode_->on_result
    end
```

**时间顺序要点**：

1. 同一 tick 批次内，因子可能多次 `bingo`，**一次** `PUB_SIG` 脉冲；
2. `PUB_MKT` 与 `PUB_SIG` 顺序依赖 batcher；take 类逻辑在 **MKT** 上读 **已更新** 的因子缓存；
3. IOC 单可能在同一 tick 内收到 ACCEPT + FILLED。

**线程**（实盘 demo 默认开策略事件线程）：上图 Ss → `regression_t` 的 `PUB_SIG` / `PUB_MKT` 和 Ts → `order_handler_t` 的 `ORD_STS` 都先进策略自己的事件队列（`strategy_engine_t`，入队时拍下行情和因子值），由策略事件线程按到达顺序处理；策略发的 `PLC_ORD` 进 Ts 的命令队列，由该账户唯一的 Ts 工作线程处理。回测、单测、Python 不开事件线程，上图的调用在调用方线程上直接发生。分层和线程见 [ARCHITECTURE.md](ARCHITECTURE.md)。

---

## 回放 vs 实盘：差异表

| 维度 | 实盘 | 回放路径 A | 回放路径 B（bridge） |
|------|------|------------|----------------------|
| **Md 来源** | CTP / ZmqMd / AmqMd | `MdReplayer` + `*.new` | 预录 `*.market_update` 或 tick+Ss |
| **Td 来源** | `mkt.Td(CTP…)` | `TdRander` / `TdMarket` 仿真 | `td_sim_i`（bridge） |
| **Signal Server** | 实时 `calc_t` | 同左 | 可跳过（因子已在文件里） |
| **策略类** | `pricer::strategy::regression_t` | 同左 | `regression_fast_t` 或 bridge 包装 |
| **Ts / 风控** | 完整 `trade_server_t` + `risk.conf` | 同左（仿真 Td） | 常 bypass Ts，用仿真 TD |
| **K 线 / bar** | 同代码路径 | 同左 | 取决于是否喂 tick |
| **init_query** | 真实 Td 查持仓/资金 | `TdRander` 跳过 | 不适用 |
| **典型 demo** | `test_ctp.py`、`demo_ctp_live` | `run_factor_replay.py`、`demo_historical_tick_replay` | `run_factor_backtest.py`、`RegressionFast` |

**不变的部分**：`msg_t` 类型码、Protobuf payload、Ss 订阅语义、regression 的 `pricer_type` 逻辑（同一套 `*_logic.cpp`）。

---

## 相关 demo 与命令

### 环境准备

```bash
bash scripts/build-replay.sh          # 回放 + C++ demo
# 或 bash scripts/build-centos7.sh    # 全量（含 ZMQ/AMQP）
export PLOUTUS_TRADING_DAY=20161111
```

### 按链路阶段

| 阶段 | 命令 | 说明 |
|------|------|------|
| 1 行情 | `bash scripts/run-ploutus.sh python2 src/examples/python/backtest/replay.py` | 录播落盘，无策略 |
| 1 CTP | `bash scripts/run-ploutus.sh python2 src/examples/python/live/test_ctp.py` | 需 SimNow 账号 |
| 2 K线+因子 | `./build/ploutus/demo_bar_factor` | 并行 bar + 因子 |
| 3 因子 | `./build/ploutus/demo_signal_single_factor` | 单因子远程 SUB_SIG |
| 3→4 全链 | `bash scripts/run-ploutus.sh python2 src/examples/python/backtest/run_factor_replay.py` | 路径 A |
| 4 策略 | `./build/ploutus/demo_historical_tick_replay` | regression + TdRander |
| 4 实盘骨架 | `./build/ploutus/demo_live_trading_system` | Ss+Ts+regression+PnL |
| 5–7 下单 | `./build/ploutus/demo_pricer_order_handler` | order_handler 专项 |
| 5–7 Ts | `bash scripts/run-ploutus.sh python2 src/examples/python/live/trade_server.py` | Python 组装并回放 |
| 中间件 | `zmqsvr.py` + `zmqmd.py` | 见 [ZMQ.md](ZMQ.md) |

### 单测（回归关键路径）

```bash
cd build-ut && ctest --output-on-failure -R 'ploutus_ut'
./ut "[trade_server]"    # Ts id 映射、拒单
./ut "[regression]"      # 策略 smoke
```

见 [tests/README.md](../tests/README.md)。

---

## 相关文档

> 完整分类索引见 [docs/README.md](README.md)。下表为与本页互补的专篇（不重复全文）。

| 主题 | 文档 |
|------|------|
| **分层、线程、队列、对账与告警** | [ARCHITECTURE.md](ARCHITECTURE.md) |
| **通信模型、本地订阅** | [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md) |
| **类型码与 Protobuf 字段** | [PROTOBUF.md](PROTOBUF.md) |
| **模块缩写 Md/Td/Ss/Ts** | [MODULES.md](MODULES.md) |
| **Signal Server、七步示例** | [signal/README.md](../src/core/signal/README.md) |
| **12 种因子算法** | [algorithm/README.md](../src/core/signal/algorithm/README.md) |
| **regression、pricer_type** | [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) |
| **因子 → 下单价格/手数** | [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) |
| **Trade Server、local_id** | [TRADE_SERVER.md](TRADE_SERVER.md) |
| **四类 JSON 配置** | [CONFIG.md](CONFIG.md) |
| **回测路径 A/B、bridge** | [BACKTEST.md](BACKTEST.md) |
| **ZMQ / AMQP** | [ZMQ.md](ZMQ.md)、[AMQP.md](AMQP.md) |
| **柜台能力矩阵** | [ADAPTERS.md](ADAPTERS.md) |
| **C++ demo 37 个索引** | [cpp/README.md](../src/examples/cpp/README.md) |
| **Python 示例** | [examples/README.md](../src/examples/README.md) |
| **学习路径 Phase 0–8** | [LEARNING.md](LEARNING.md) |
| **排错（拒单、构建）** | [TROUBLESHOOTING.md](TROUBLESHOOTING.md) |

### 建议阅读顺序（全链路）

1. [MODULES.md](MODULES.md) — 名字对照  
2. **本文** — 端到端业务链  
3. [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md) — 消息怎么传  
4. [signal/README.md](../src/core/signal/README.md) + [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) + [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) — 因子、下单决策与策略细节  
5. [TRADE_SERVER.md](TRADE_SERVER.md) — 下单与风控  
6. [BACKTEST.md](BACKTEST.md) — 跑通一条回放  

---

## 附录：配置文件与源码对照

| 配置文件 | 解析器 | 消费方 |
|----------|--------|--------|
| `signals.conf` | `signal_parser_t` | Signal Server / `calc_t` |
| `symbol_list.conf` | `symbol_parser_t` | Md、Ss、策略、风控 |
| `strategy_info.conf` | `strategy_parser_t` | `regression_t` 系数、`pricer_type` |
| `strategy.conf` | `strategy_parser_t` | 部分策略参数 |
| `risk.conf` | `risk_config_t::parse` | `order_ledger_t` / `margin_rule_t` / `max_size_rule_t` / `account_guard_t` |

| 链路阶段 | 核心源文件 |
|----------|------------|
| CTP Md | `src/adapters/ctp/md_exchange_t.cpp` |
| Signal Server | `src/core/signal/signal_server_t.cpp` |
| 因子计算 | `src/core/signal/calc_t.cpp`、`algorithm/*` |
| K 线聚合 | `src/core/pricer/strategy/utils.h`（`update_bar_data`） |
| 策略主类 | `src/core/pricer/strategy/regression_t.cpp` |
| take 逻辑 | `src/core/pricer/strategy/modes/take_mode_t.cpp` |
| bar 逻辑 | `modes/bar_interval_mode_t.cpp`、`modes/volume_bar_mode_t.cpp` |
| 下单 | `src/core/pricer/strategy/order_handler_t.cpp` |
| Trade Server | `src/core/trade/server/trade_server_t.cpp` |
| 准入规则 | `src/core/trade/risk/order_rules_t.cpp` |
| 账本 / id 映射 | `src/core/trade/ledger/order_ledger_t.cpp` |
| 回报路由 | `src/core/trade/order/order_router_t.cpp` |
