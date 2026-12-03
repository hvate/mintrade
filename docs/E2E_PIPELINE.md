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
| 谁审核订单、谁记持仓？ | `trade_server_t` | `position_manager_t` + `order_manager_t` + 自成交检查 |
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
        PM["position_manager_t\nrisk.conf"]
        OM["order_manager_t"]
        STC["self_trade_checker_t"]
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
    Ts --> SM --> PM --> STC --> OM
    Ts -->|"PLC_ORD"| Td
    Td -->|"ORD_STS"| Ts
    Ts -->|"ORD_STS"| OH
    OH --> Reg
```

图中：`SM`=`strategy_manager_t`，`PM`=`position_manager_t`，`STC`=`self_trade_checker_t`，`OM`=`order_manager_t`（调用顺序外→内）。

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
| CTP 连接 JSON | 模板 [`config/ctp_config.example.json`](../config/ctp_config.example.json)（复制为本地 `ctp_config.json`，经 `PLOUTUS_CTP_CONFIG` 加载；**勿提交真实密码**） |

| Demo / 脚本 | 说明 |
|-------------|------|
| `src/examples/python/test_ctp.py` | Python CTP 行情 + TickDumper |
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
                                               ploutus::signal::market_data_t * md)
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

见 `regression_t_bar_interval_logic.cpp`。

### 2.4 `VOLUME_BAR`：成交量 bar

在 `volume_bar_md_logic()` 中：

- 记录 `md_->volume` 增量，达到 `volume_thresh` 视为一根 **成交量 bar** 完成；
- 再结合信号样本做决策（与 `BAR_INTERVAL` 类似用 `sample_signals_`）。

### 2.5 Demo：`demo_bar_factor`

**同一 tick 流**上并行演示：

- 直连 `SUB_MKT` → `update_bar_data()` 打印 OHLCV；
- 并行 `Ss` → `PUB_SIG` 打印 `rb_tv` / `rb_bv` 因子。

```bash
PLOUTUS_CONFIG_DIR=src/examples/python \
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

`regression_t::recv` 按消息类型分支：`ACK_SIG`/`ACK_MKT` 完成订阅；`PUB_SIG` 调 `update_signal`；`PUB_MKT` 更新时段/盘口状态并按 `pricer_type` 调 `*_md_logic()`；`ORD_STS` 调 `*_result_logic()`。策略状态：`INIT` → `READY`（订阅 ACK）→ `TRADING`（`start()`）→ `STOPPED` / `PSEUDO_TRADING`；另有 `mkt_status`（涨跌停）与 `time_status`（交易时段）。

**专篇**（`pricer_type` 完整列表、`NEXT_TICK_MR` 阈值与 smoke 数字例、`exec_mode` 定价、手数）：[SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)、[pricer/strategy/README.md](../src/core/pricer/strategy/README.md)。

---

## 阶段 5：下单（order_handler → Trade Server → Td）

策略经 `order_handler_t` 构造 `PLC_ORD`（`smart_limit_order`、`gfd_limit_order` 等）发给 `trade_server_t`；Ts 分配 **策略 local_id**、过装饰器链 **`strategy_manager_t` → `position_manager_t` → `self_trade_checker_t` → `order_manager_t`**，通过后转发 Td；`ORD_STS` 沿原路回到策略（Td id 在 `NEW` 时映射为策略 id）。风控拒单**不转发**柜台，策略立即收到 `ORD_STS`。

**专篇**（`exec_mode` 定价、smoke 数字例、local_id 映射、`init_query`）：[SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) §2–4、[TRADE_SERVER.md](TRADE_SERVER.md)。

---

## 阶段 6：订单管理（`order_manager_t`）

> Trade Server 侧行为详见 [TRADE_SERVER.md](TRADE_SERVER.md)。

### 6.1 职责

维护每张单的 **`state_t`**（`id2state_`）：

| 字段 | 含义 |
|------|------|
| `place_order` | 原始报单 |
| `filled_volume` / `remain_volume` / `cancel_volume` | 成交量 |
| `avg_filled_price` | 加权均价（Td 常为 0，Ts/OM 合并） |
| `done` | 是否终态 |
| `order_results` | 回报历史 |

### 6.2 状态流转（概念）

```mermaid
stateDiagram-v2
    [*] --> PrePlace: PLC_ORD 进入 Ts
    PrePlace --> Rejected: pre_place 失败
    PrePlace --> PendingNew: 转发 Td
    PendingNew --> Accepted: ORD_STS ACCEPT
    Accepted --> Partial: 部分成交
    Partial --> Filled: 全部成交
    Accepted --> Canceled: 撤单
    Partial --> Canceled: 撤单
    Rejected --> [*]
    Filled --> [*]
    Canceled --> [*]
```

### 6.3 `pre_on_result` 做什么

每次 `ORD_STS`（非 NEW/ACCEPT）进入 `order_manager_t::pre_on_result`：

- 更新成交量、剩余量、撤单量；
- 重算 `avg_filled_price`；
- 追加到 `order_results` 列表；
- 若 `result.done()`，标记 `state.done = true`。

策略侧 `order_handler_t::recv(ORD_STS)` 再更新 `position_monitor_t`（theo/current 仓位）并 `chain_recv` 给 `regression_t::*_result_logic`。

---

## 阶段 7：仓位与风控（`position_manager_t` / `risk.conf`）

> `risk.conf` 字段与拒单码详见 [CONFIG.md](CONFIG.md)、[TRADE_SERVER.md](TRADE_SERVER.md)。

### 7.1 `risk.conf` 主要字段

| 字段 | 作用 |
|------|------|
| `total_margin` | 剩余可用保证金 |
| `default_max_size` / `max_size` | 单合约最大持仓手数 |
| `default_max_net_size` / `max_net_size` | 最大净持仓 |
| `margin` | 每合约保证金率 |
| `close_order` | 平仓顺序偏好 |
| `long_yesterday` / `long_today` / `short_*` | 初始持仓（仿真/回放） |

加载：`position_manager_t::reload_config()` / `reload_position()`；Ts 暴露 `reload_config()`、`log_position()`。

### 7.2 下单前检查 `pre_place_order`

顺序（见 [`position_manager_t.cpp`](../src/core/trade/position_manager_t.cpp)）：

1. `check_price_limit` → 失败则 `EXCEED_PRICE_LIMIT`
2. `check_max_size` → 失败则 `EXCEED_MAX_POS`
3. `get_direction`（OPEN / CLOSE_TODAY / CLOSE_YESTERDAY）
4. 若 OPEN：`check_margin` → 失败则 `EXCEED_MARGIN`
5. `add_processing_volume` 预占在途量；`g_processing_volume_committed = true`

### 7.3 回报后更新持仓 `pre_on_result`

按 `direction`（OPEN / CLOSE_TODAY / CLOSE_YESTERDAY）更新：

- `bought` / `shorten`（今仓）
- `bought_yesterday` / `shorten_yesterday`
- `buying` / `shorting` / `selling` / `covering`（在途）

### 7.4 拒单原因码

| `reject_reason_t` | 含义 | 常见原因 |
|-------------------|------|----------|
| `NO_ERROR` | 正常 | — |
| `EXCEED_PRICE_LIMIT` | 限价越界 | `symbol_list.conf` 的 `max_price`/`min_price` |
| `EXCEED_MAX_POS` | 超最大持仓 | `max_size` 为 0、port 未配 |
| `EXCEED_MARGIN` | 保证金不足 | `total_margin` 过小 |
| `SELF_TRADE` | 自成交 | `self_trade_checker_t` 拦截 |

风控拒单：**不转发 Td**，策略立即收到 `ORD_STS`（`done=true`）。

### 7.5 策略侧 vs Ts 侧持仓

| 层次 | 组件 | 用途 |
|------|------|------|
| Trade Server | `position_manager_t` | 真实风控、保证金、今昨仓 |
| 策略 | `position_monitor_t` | 理论仓 `theo_position`、当前仓 `current_position`、PnL 估算 |

两者通过回报同步；策略在 tick 上做的 `theo_position` 用于防止重复发单。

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
    participant PM as position_manager_t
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
    Ts->>PM: pre_place_order 风控
    alt 拒单
        Ts->>OH: recv ORD_STS REJECT
    else 通过
        Ts->>Td: PLC_ORD
        Td->>Ts: ORD_STS NEW（映射 id，不上报）
        Td->>Ts: ORD_STS ACCEPT / FILLED
        Ts->>PM: on_result 更新持仓
        Ts->>OH: recv ORD_STS（策略 local_id）
        OH->>Reg: chain_recv → take_result_logic
    end
```

**时间顺序要点**：

1. 同一 tick 批次内，因子可能多次 `bingo`，**一次** `PUB_SIG` 脉冲；
2. `PUB_MKT` 与 `PUB_SIG` 顺序依赖 batcher；take 类逻辑在 **MKT** 上读 **已更新** 的因子缓存；
3. IOC 单可能在同一 tick 内收到 ACCEPT + FILLED。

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
export PLOUTUS_CONFIG_DIR=src/examples/python
export PLOUTUS_TRADING_DAY=20161111
```

### 按链路阶段

| 阶段 | 命令 | 说明 |
|------|------|------|
| 1 行情 | `bash scripts/run-ploutus.sh python2 src/examples/python/replay.py` | 录播落盘，无策略 |
| 1 CTP | `bash scripts/run-ploutus.sh python2 src/examples/python/test_ctp.py` | 需 SimNow 账号 |
| 2 K线+因子 | `./build/ploutus/demo_bar_factor` | 并行 bar + 因子 |
| 3 因子 | `./build/ploutus/demo_signal_single_factor` | 单因子远程 SUB_SIG |
| 3→4 全链 | `bash scripts/run-ploutus.sh python2 src/examples/python/run_factor_replay.py` | 路径 A |
| 4 策略 | `./build/ploutus/demo_historical_tick_replay` | regression + TdRander |
| 4 实盘骨架 | `./build/ploutus/demo_live_trading_system` | Ss+Ts+regression+PnL |
| 5–7 下单 | `./build/ploutus/demo_pricer_order_handler` | order_handler 专项 |
| 5–7 Ts | `bash scripts/run-ploutus.sh python2 src/examples/python/trade_server.py` | Python 组装并回放 |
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
| **C++ demo 38 个索引** | [cpp/README.md](../src/examples/cpp/README.md) |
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
| `risk.conf` | `risk_parser_t` | `position_manager_t` |

| 链路阶段 | 核心源文件 |
|----------|------------|
| CTP Md | `src/adapters/ctp/md_exchange_t.cpp` |
| Signal Server | `src/core/signal/signal_server_t.cpp` |
| 因子计算 | `src/core/signal/calc_t.cpp`、`algorithm/*` |
| K 线聚合 | `src/core/pricer/strategy/utils.h`（`update_bar_data`） |
| 策略主类 | `src/core/pricer/strategy/regression_t.cpp` |
| take 逻辑 | `src/core/pricer/strategy/regression_t_take_logic.cpp` |
| bar 逻辑 | `regression_t_bar_interval_logic.cpp`、`regression_t_volume_bar_logic.cpp` |
| 下单 | `src/core/pricer/strategy/order_handler_t.cpp` |
| Trade Server | `src/core/trade/trade_server_t.cpp` |
| 订单管理 | `src/core/trade/order_manager_t.cpp` |
| 仓位风控 | `src/core/trade/position_manager_t.cpp` |
