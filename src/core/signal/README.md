# Signal Server（`src/core/signal/`）

**Signal Server（信号服务，`signal_server_t`）** 将行情 `market_data_t` 按 `signals.conf` 中的定义计算为 **信号（signal）**，经 `PUB_SIG` 推送给策略或落盘组件。业界常称的「因子 / alpha」在本项目中统一叫 **信号**；算出的标量存在 `signal_t.value`。Python 入口为 `mkt.Ss(md, multithread=True)`，对应 C++ `signal_server_t::new_signal_server`。

| 使用场景 | 典型入口 | `SUB_SIG` 模式 |
|----------|----------|----------------|
| Python 策略 / 回调 | `prc.Strategy(..., ss)`、`SignalDumper` | 本地 `is_local=true`（读 cacher） |
| 因子调试 / 网络式回调 | `demo_signal_factor_print`、Python 订阅 | 远程（protobuf `signal_t`，可含 `more` 链） |
| 路径 B 落盘 | `dump_market_update.py` / `demo_dump_market_update` | 远程 Signal Server 算因子 → `SignalDumper` |
| 路径 B 回测 | `RegressionFast` | bridge 内 `ss_t` 读预录 `signals[]`（非本目录） |

完整回测流程（录播、`market_update`、bridge PnL）见 [BACKTEST.md](../../../docs/BACKTEST.md)；策略 `recv` 与本地订阅读缓存见 [pricer/strategy/README.md](../pricer/strategy/README.md)。本页描述 **因子计算全链路**：配置 → Signal Server（`calc_t` + [`algorithm/*`](algorithm/README.md)）→ `PUB_SIG` → 策略线性组合；**订阅接线与 tick 路径**见 **§3.1**、**§4**。

核心设计：**配置驱动**（JSON → `signal_parser_t` → `algorithm_factory_t`）、**按信号名单例 `calc_t`**（多订阅者共享）、**按合约 fan-out**（`map_reducer_t`）。

命名空间：`ploutus::signal`。头文件通过 [`include/ploutus/signal/`](../../../include/ploutus/signal/) symlink 发布（`bash scripts/create-include-symlinks.sh`）。

---

## 1. 在整体架构中的位置

Ploutus 因子由 **Signal Server（`signal_server_t`）** 负责：启动时加载 `signals.conf` 与 `symbol_list.conf`；策略通过 `SUB_SIG` 订阅因子名；Signal Server 按合约向行情源（`MdReplayer` 或实盘 `md_exchange`）发 `SUB_MKT`，每收到 tick（`PUB_MKT`）驱动对应 `calc_t` 更新；算法就绪后 `PUB_SIG`；策略（如 `regression_t`）按 `strategy_info.conf` 系数做线性组合。

```
Md（md_exchange / MdReplayer）
    ↓ SUB_MKT / PUB_MKT
signal_server_t（Signal Server）
    ├─ map_reducer_t（按合约 fan-out）
    ├─ calc_t + algorithm/*（按 signals.conf 算因子）
    └─ merger_t（remote）或 cacher_t + pinger_t（local）
    ↓ PUB_SIG / ACK_SIG
Strategy / SignalDumper / bridge::ss_t / Python 回调
```

```mermaid
flowchart TB
    subgraph Config["配置"]
        SC[signals.conf]
        SL[symbol_list.conf]
        ST[strategy_info.conf 系数]
    end

    subgraph MD["行情"]
        Live[md_exchange / ZMQ]
        Replay[MdReplayer 录播]
    end

    subgraph SS["Signal Server"]
        Srv[signal_server_t]
        MR[map_reducer_t 按合约]
        Calc[calc_t 按信号名]
        Algo[algorithm/* bv_t tv_t ...]
        Batch{is_local?}
        Merger[merger_t 远程]
        Cacher[cacher_t + pinger_t 本地]
    end

    subgraph Strategy["策略"]
        Reg[regression_t]
        Combine[update_signal 加权求和]
    end

    SC --> Srv
    SL --> Srv
    Live -->|PUB_MKT| MR
    Replay -->|PUB_MKT| MR
    Srv --> MR
    MR --> Calc
    Calc --> Algo
    Algo --> Calc
    Calc --> Batch
    Batch -->|remote| Merger
    Batch -->|local| Cacher
    Merger -->|PUB_SIG protobuf| Reg
    Cacher -->|PUB_SIG 空脉冲| Reg
    ST --> Combine
    Reg --> Combine
```

| 对比 | Signal Server | bridge `ss_t` |
|------|-----|----------------|
| 因子来源 | 实时 `calc_t` + 算法 | 录播文件内嵌或手工 `feed` |
| 行情 | 向 Md 发 `SUB_MKT` | 读 tick / `market_update` 字段 |
| 本地订阅 | `cacher_t` + 空脉冲 | 同名 map，策略读快照 |

Python 组装（与 [pricer/README.md](../pricer/README.md) 一致）：

```python
ss = mkt.Ss(md, multithread=False)   # 回放建议 False
strat = prc.Strategy(name, day, ts, ss)
```

---

## 2. 目录与文件

```
src/core/signal/
├── signal_server_t.*     # Signal Server 入口：SUB_SIG / SUB_SYM、订阅表、组装下游组件
├── map_reducer_t.*       # 按合约订阅行情，向多个 calc 分发 PUB_MKT（可多线程 map）
├── calc_t.*              # 单因子实例：ACK/PUB 状态机 + algorithm 驱动
├── merger_t.*            # 远程订阅：同一 tick 内合并多条 PUB_SIG（protobuf linked list）
├── pinger_t.*            # 本地订阅：batch 结束时用空 PUB_SIG 通知「本 tick 因子已齐」
├── cacher_t.*            # 本地 ACK/PUB 的轻量结构体缓存（signal_t / market_data_t）
├── batcher_i.h           # map_reducer 每 tick 的 start/stop 钩子
├── algorithm_factory_t.* # 按 var 类型构造 algorithm/*
├── market_data_t.h       # 本地行情快照（非 protobuf）
├── signal_t.h            # 本地 ACK 用 signal 结构（非 protobuf）
└── algorithm/
    ├── algorithm_i.h     # process / is_ready / get_val
    ├── datum_t.h         # 按时间窗口滚动样本
    └── bv_t, rel_t, ret_t, tv_t, vi_t, wd_t, dv_t, ov_t, do_t, ts_t, bd_t, bo_t
```

配置解析在 [`src/core/utils/signal_parser_t.*`](../utils/signal_parser_t.h)（读 `conf_t` 的 `"signal"` 段，非本目录实现）。

---

## 3. 核心类型

| 类 | 继承 / 形态 | 职责 |
|----|-------------|------|
| `signal_server_t` | `public sender_i` | 处理 `SUB_SIG` / `UNS_SIG` / `SUB_SYM` / `UNS_SYM`；维护 `signal2calc_`、`contract2mapreducer_`、per-receptor 的 merger/pinger/wrapper。持锁只改账本，ACK 与发给 Md 的请求放锁后做（§4.10） |
| `map_reducer_t` | `receptor_i` | 对某一 **合约** 向 Md 发 `SUB_MKT`（Ss 放锁后调 `subscribe`），收到 `PUB_MKT` 后 **map** 到各 `calc_t`；batch 前后调用 `batcher_i`。`add` / `del` 只改账本，分发按订阅者快照放锁回调 |
| `calc_t` | `receptor_i` | 每个 **信号名** 唯一实例，多订阅者共享；`algorithm_factory_t::create` 建算法；就绪后 `PUB_SIG`。`add` 只登记，返回应答状态由调用方放锁后回 `ACK_SIG` |
| `merger_t` | `batcher_i` + `receptor_i` | `is_local=false`：同 map 周期内多条因子链成 `signal_t.more`，`stop()` 把整条链换出来、放锁后一次性下发 |
| `pinger_t` | `batcher_i` | `is_local=true`：周期内有因子更新则 `bingo()`，`stop()` 发 **buf=null** 的 `PUB_SIG` 脉冲 |
| `cacher_t` / `md_cacher_t` | `receptor_i` | 将 protobuf ACK/PUB 转为本地 struct，供 bridge / 策略同步读。每个本地订阅各有一份，由行情 / 因子线程写，订阅者只读；两者都按 seqlock 写一整条（`begin_update` / `end_update`），跨线程读配套数值用 `snapshot()`；`md_cacher_t` 在新 tick 档位变少时把多出的档位清回价 0、量 0 |
| `algorithm_factory_t` | 静态工厂 | 解析 `signal_parser_t` + `symbol_parser_t`，组装 `calc`/`pwr`/`post`/`field` 等函数对象；`is_supported` 供 Ss 订阅前检查配置 |
| `signal_parser_t` | 静态解析器 | 读 `conf_t["signal"]`，提供 `get_var/calc/pwr/mode/len/port/dep` 等（[`signal_parser_t.*`](../utils/signal_parser_t.h)） |
| `algorithm_i` / `datum_t` | 算法接口 / 窗口 | `process` / `is_ready` / `get_val`；按交易所时间戳滚动 `len` 秒窗口 |
| `subscriber_t` | 基类 | 策略侧 `subscribe_signal`（固定 `is_local=true`）（[`subscriber_t.cpp`](../pricer/strategy/subscriber_t.cpp)） |
| `regression_t` | 策略 | 订阅因子、收 `PUB_SIG`、`update_signal` 线性组合、下单（[`regression_t*.cpp`](../pricer/strategy/regression_t.cpp)） |
| `md_replayer_t` | 行情 | 录播：读二进制 protobuf tick，发 `PUB_MKT`（[`md_replayer_t.*`](../backtest/exchange/md_replayer_t.h)） |
| `regression_fast_t::ss_t` | bridge 因子源 | 路径 B：从 `market_update` 读预录 `signals[]`，**不**调用 algorithm（[`regression_fast_t.cpp`](../backtest/bridge/regression_fast_t.cpp)） |

`SUB_SIG` 处理入口是 `signal_server_t::sub_sig`：锁外先用 `signal_parser_t::is_valid` + `algorithm_factory_t::is_supported` 检查配置，不支持就回拒绝的 `ACK_SIG`；通过后在锁里调 `add_signal` 接线：

```259:265:src/core/signal/signal_server_t.cpp
    const bool local = sub_sig.is_local();
    auto batcher = get_batcher(local, receptor);
    auto calc = get_calc(name, deferred);
    auto wrapper = get_wrapper(local, receptor);

    // calc 已有结论（已就绪 / 已出错）时这个新下游的 ACK_SIG 由这里放锁后回；否则等 calc 收齐 ACK_MKT 统一回
    const ack_state_t sig_state = calc->add(wrapper);
```

后面按 `port`（有 `dep` 时再加 `dep`，同一个合约只登记一次）逐个合约调 `get_map_reducer(contract, deferred)->add(calc, batcher)`。`calc->add` / `map_reducer->add` 只改账本，返回 `ack_state_t`：已经有结论（`kAccepted` / `kRejected`）的 ACK 记进 `deferred`，新建的 `map_reducer` 要发的 `SUB_MKT` 也记进去，放锁后 `run_deferred` 统一做。

### 3.1 `SUB_SIG` 接线：`add_signal` 在做什么

策略 `subscribe_signal(name, receptor)` 最终发到 Signal Server 一条 `SUB_SIG`，携带信号名、`is_local`、以及策略自己的 `receptor`（收 `ACK_SIG` / `PUB_SIG`）。`add_signal` 完成 **「谁算、谁收、订哪路行情」** 的接线：

| 行 | 代码 | 作用 |
|----|------|------|
| 1 | `get_batcher(is_local, receptor)` | 为本策略取 **批处理器**：远程 → `merger_t`（同 tick 多因子合并）；本地 → `pinger_t`（batch 末发空脉冲） |
| 2 | `get_calc(name, deferred)` | 按 **信号名** 查找或创建 `calc_t`；同名信号多订阅者 **共享** 同一计算器；行情订阅被拒过的旧 `calc` 丢掉重建 |
| 3 | `calc->add(get_wrapper(...))` | 把本策略挂到 `calc` 的订阅列表；wrapper 决定因子怎么递给它（见下表）；`calc` 已就绪 / 已出错时这次的 `ACK_SIG` 放锁后回 |
| 4 | `get_contract(get_port(name))` | 从 `signals.conf` 取 `port`（如 `rb`），经 `symbol_list.conf` 映射实际合约（如 `rb1705`） |
| 5 | `get_map_reducer(contract, deferred)->add(calc, batcher)` | 把 `calc` 挂到该合约的行情分发节点；首次有人订此合约（或上次被 Md 拒了）时新建节点，放锁后向 Md 发 `SUB_MKT` |

`get_wrapper(is_local, receptor)` 返回值：

| `is_local` | 返回 | 因子到策略的路径 |
|------------|------|------------------|
| `false`（远程） | `merger_t` | `calc` → `PUB_SIG` → merger 合并 → 策略 `recv` |
| `true`（本地，策略默认） | `cacher_t` + `pinger_t` | `calc` → `PUB_SIG` → cacher 写本地 struct → pinger batch 末发空脉冲 |

若信号含 `dep`（如 `rel`），**同一个 `calc`** 再挂到对冲合约的 `map_reducer`；两条合约都 `ACK_MKT` 后 `calc_t` 才进入 `kAllReady` 并开始正常 `PUB_SIG`。

接线完成后的数据关系：

```
策略 SUB_SIG("rb_bv_...")
    ├─ get_calc        → 创建/复用 calc_t（算 rb_bv 的算法）
    ├─ calc->add(wrapper) → 策略通过 merger 或 cacher 收结果
    └─ map_reducer(rb1705)->add(calc, batcher)
           └─ 放锁后向 Md 订 rb1705；每条 PUB_MKT → batch → calc → wrapper → 策略
```

---

## 4. 消息与事件流

架构总览见 §1；本地/远程 `SUB_SIG` 语义见 [SENDER_RECEPTOR.md](../../../docs/SENDER_RECEPTOR.md)。§3.1 讲完订阅接线后，本节描述 **每条 tick 从行情到策略** 的完整路径。

### 4.0 订阅阶段

1. 策略 `subscribe_signal(name, receptor)` → `SUB_SIG`（本地默认 `is_local=true`）
2. `signal_server_t::sub_sig`：校验 conf（不支持回拒绝 `ACK_SIG`）→ §3.1 接线（持锁只改账本）→ 放锁后 `map_reducer` 向 Md 订 `SUB_MKT`、回已有结论的 ACK
3. 若因子含 `dep`，`calc` 挂到两条 `map_reducer`（`port` 与 `dep` 各一）
4. `calc_t` 收到 `port` 与 `dep` 的 `ACK_MKT` 均成功后（`kAllReady`），放锁后向订阅者发 `ACK_SIG`；任一路被拒则发拒绝的 `ACK_SIG`（`kError`）

### 4.1 单 tick 总流程（`map_reducer_t`）

Md 发出 `PUB_MKT` 后，`map_reducer_t::handle_data` 先拿 dispatch 锁、在 state 锁里取当前订阅者快照，放掉 state 锁后分三阶段（订阅者抛异常只记日志，`start` / `stop` 始终配对）：

```
PUB_MKT 到达 map_reducer(rb1705)
    │
    ├─ beg_batch()     所有 batcher.start()（merger 进入合并模式 / pinger 计数+1）
    │
    ├─ map()           对该合约上每个 calc_t 调用 recv(PUB_MKT)
    │                      └─ calc_t::handle_data → algorithm::process
    │                      └─ 若就绪 → pub_sig() → wrapper（cacher 或 merger）
    │
    └─ end_batch()     所有 batcher.stop()
                           ├─ 远程：merger 把本 tick 所有因子链成一条 PUB_SIG 下发
                           └─ 本地：pinger 若有更新，发空 PUB_SIG 脉冲
```

**为何需要 batch？** 同一 tick 可能更新多个因子（如 `rb_bv` 与 `rb_tv`）。远程用 `merger_t` 合成带 `more` 链的一条消息；本地用 `pinger_t` 在 tick 末尾统一通知策略「缓存已刷新」。

### 4.2 `calc_t` 状态机与发布门控

`calc_t` 用位标志控制何时可向策略发布：

| 标志 | 值 | 含义 |
|------|-----|------|
| `kSrcReady` | 0x1 | `port` 对应合约的 `ACK_MKT` 已成功 |
| `kDepReady` | 0x2 | 无 `dep` 时构造时默认置位；有 `dep` 时等对冲合约 `ACK_MKT` |
| `kAllReady` | 0x3 | `kSrcReady \| kDepReady`；可发 `ACK_SIG` 并允许 `PUB_SIG` |
| `kError` | 0x4 | 某路行情订阅被拒：向订阅者回拒绝的 `ACK_SIG`，之后的 tick 不再计算（只提示一次）；下次有人订同名因子时丢掉这个 `calc` 重建、重新订行情 |

收到 `ACK_MKT` 时，根据合约名判断是 `port` 还是 `dep`（两者是同一个合约时一条 ACK 两边都算就绪）；结论在锁里定，`ACK_SIG` 放锁后交付：

```130:151:src/core/signal/calc_t.cpp
        void handle_result(const subscription_result_t& result)
        {
            std::vector<std::shared_ptr<receptor_i>> receptors;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                // 已就绪或已出错：结论已经交付过，后来的 ACK_MKT 不再改状态
                if (state_ == kAllReady || (state_ & kError)) return;

                if (result.is_accept())
                {
                    // port 与 dep 是同一个合约时，一条 ACK 两边都算就绪
                    state_ |= (result.name() == port_contract_ ? kSrcReady : 0) | (result.name() == dep_contract_ ? kDepReady : 0);
                    if (state_ != kAllReady) return;
                }
                else
                {
                    state_ |= kError;
                    PLOUTUS_LOGW("{} signal {} rejected: md refused contract {}", k_log_tag, signal_->name(), result.name());
                }
                receptors = receptors_;
            }
            ack_sig(receptors, result.is_accept());
```

在 `kAllReady` 之前，即使算法窗口已满也 **不会** `PUB_SIG`；策略应先收到 `ACK_SIG` 再消费因子值。

### 4.3 单 tick 计算：`handle_data`

每条 tick 进入 `calc_t` 后的核心逻辑（全程持 `calc_t` 的锁；`PUB_SIG` 的下游 merger / cacher 收到后只改自己的缓存，不往外调）：

```154:177:src/core/signal/calc_t.cpp
        void handle_data(const market_data_t& md)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (state_ & kError)
            {
                // 行情订阅被拒的另一条腿还会来 tick：不算了，只提示一次
                if (!error_logged_)
                {
                    error_logged_ = true;
                    PLOUTUS_LOGW("{} signal {} in error state, ignore mkt data from {}", k_log_tag, signal_->name(), md.contract());
                }
                return;
            }

            algorithm_->process(md);

            // 没就绪说明策略还没收到 ACK_SIG，这时不发 PUB_SIG
            if (algorithm_->is_ready() && state_ == kAllReady)
            {
                signal_->set_contract(md.contract());
                signal_->set_value(algorithm_->get_val());
                signal_->set_time(md.timestamps().exchange());
                signal_->set_local_time(md.timestamps().dataserver());
                pub_sig();
```

逐步说明：

1. **`algorithm_->process(md)`** — 从 `market_data_t` 取盘口/成交/价格，写入 `datum_t` 滚动窗口；无效行情跳过。
2. **`algorithm_->is_ready()`** — 窗口首尾 tick 交易所时间差 ≥ `len` 秒；预热期内只积累、不发布。
3. **两条件同时满足才 `pub_sig()`** — 窗口已满 **且** `state_ == kAllReady`。
4. **`pub_sig()`** — 向 `receptors_` 里所有 wrapper 广播 `PUB_SIG`（payload 为 protobuf `signal_t`）。

以 `rb_bv_DIFF_LINEAR_SHIFT_1s` 为例：每条 rb1705 tick → `bv_t` 算买卖量差 → 1 秒窗口满 → `get_val()` 得 SHIFT 差分 → 写入 `signal_t.value` → 下发。

### 4.4 本地路径（`is_local=true`）

策略默认同进程本地订阅（[`subscriber_t.cpp`](../pricer/strategy/subscriber_t.cpp)）。

**`cacher_t` 收到 `PUB_SIG`** — 把 protobuf 按 seqlock 写进本地 `ploutus::signal::signal_t`（一次 `PUB_SIG` 一个版本），并 `pinger_->bingo()`；**此时还不通知策略**：

```81:90:src/core/signal/cacher_t.cpp
        case msg_t::PUB_SIG:
        {
            // 一次 PUB_SIG 作为一个版本写入：跨线程读者经 snapshot() 不会读到新值配旧时间戳
            auto& sig = *reinterpret_cast<const protobuf::signal_t*>(msg.buf);
            signal_.begin_update();
            signal_.time = sig.time();
            signal_.value = sig.value();
            signal_.local_time = sig.local_time();
            signal_.end_update();
            pinger_->bingo();
```

`name` / `contract` / `is_accept` 只在 `ACK_SIG` 时写一次；`contract` 是因子本合约（`port`），有 `dep` 的因子也不随触发的 tick 变。策略跨线程读 value 与时间戳要配套时用 `signal_t::snapshot()`（`regression_t::update_signal`、`model_dumper_t`、`signal_dumper_t` 都这样读）。

**`pinger_t::stop()`** — `map_reducer` 的 `end_batch()` 触发；最外层 `stop` 且本 tick 有因子更新时，策略收到 **`PUB_SIG` 且 `buf == nullptr`**（同步脉冲，数值在 cacher 里）：

```36:63:src/core/signal/pinger_t.cpp
void pinger_t::stop()
{
    // 原子地检查 op_count_ 是否 > 0，若是则减 1；若已为 0 则不操作，防止下溢
    uint32_t expected = op_count_.load(std::memory_order_relaxed);
    while (expected > 0)
    {
        if (op_count_.compare_exchange_weak(expected, expected - 1, std::memory_order_acq_rel, std::memory_order_relaxed)) break;  // 成功; excepted 保持减1之前的旧值
        // CAS 失败，expected 已被 reload，继续重试
    }

    if (expected == 0)
    {
        // op_count_ 已经是 0，说明 start/stop 配对失衡
        PLOUTUS_LOGW("[signal_pinger] stop() called with op_count_ already 0");
        return;
    }

    if (expected > 1)
    {
         // 减 1 后仍 > 0，说明还有其他操作在进行，不需要 ping
        return;
    }

    bool expected_ping = true;
    if (need_ping_.compare_exchange_strong(expected_ping, false, std::memory_order_acq_rel, std::memory_order_relaxed))
    {
        msg_t ack = { msg_t::PUB_SIG, nullptr };
        if (auto receptor = receptor_.lock()) receptor->recv(ack);
```

### 4.5 远程路径（`is_local=false`）

调试、`SignalDumper`、跨进程订阅走此路径。

**batch 内暂存** — `merger->start()` 后 `merging_count_>0`，各 `calc` 的 `PUB_SIG` 链到 `signal_.more`，不立即给策略（批外的 `PUB_SIG` 丢弃）：

```37:46:src/core/signal/merger_t.cpp
        case msg_t::PUB_SIG:
        {
            auto& sig = *reinterpret_cast<const signal_t*>(msg.buf);
            std::lock_guard<std::mutex> lock(mutex_);
            // 批外的 PUB_SIG 没人 flush，不收（calc 只在 map_reducer 分发的批里发 PUB_SIG）
            if (!merging_count_) return;

            // 同 tick 的因子链到 signal_.more 上，批结束一起下发
            cur_signal_ = cur_signal_ ? cur_signal_->mutable_more() : &signal_;
            *cur_signal_ = sig;
```

**batch 末一次性下发** — 最外层 `merger->stop()` 在锁里把整条链 `Swap` 出来，放锁后作为一条 `PUB_SIG` 发给策略；策略在这个回调里再订阅、退订不会撞上 merger 的锁。多线程模式下各 `calc` 的 `recv(PUB_MKT)` 在线程池中并行，本批全部做完（含订阅者抛异常）才进入 `end_batch()`。

### 4.6 策略如何消费

`regression_t` 简化流程：

```
init_signal()
    └─ 读 strategy_info.conf 的 signals: { "rb_bv_...": 0.5, "rb_tv_...": 0.3 }
    └─ 对每个名字 subscribe_signal() → SUB_SIG

收到 ACK_SIG → 订阅成功，开始等因子

收到 PUB_SIG（本地：空脉冲；远程：带 value 的 protobuf）
    └─ update_signal()：各因子 value × 系数加权求和 → signal_value
    └─ 结合 threshold、tgt_px 等决定是否下单（见 §9、[SIGNAL_TO_ORDER.md](../../../docs/SIGNAL_TO_ORDER.md)）
```

**计算与使用分离**：`signals.conf` 定义怎么算；`strategy_info.conf` 定义用哪些、权重多少。

### 4.7 带 `dep` 的信号（如 `rel`）

`calc` 挂到 **两个** `map_reducer`（§3.1）。`calc_t` 从两路都收 `PUB_MKT`：`port` tick 更新主力侧，`dep` tick 更新对冲侧。仅当 `kSrcReady | kDepReady == kAllReady` 后才开始 `PUB_SIG`。

### 4.8 时序图（本地订阅，单因子）

```mermaid
sequenceDiagram
    participant Md
    participant MR as map_reducer
    participant Calc as calc_t
    participant Cache as cacher_t
    participant Ping as pinger_t
    participant Strat as regression_t

    Md->>MR: PUB_MKT (rb1705 tick)
    MR->>Ping: start()
    MR->>Calc: recv(PUB_MKT)
    Calc->>Calc: algorithm.process + is_ready?
    Calc->>Cache: PUB_SIG (value=0.42)
    Cache->>Cache: 写入 signal_.value
    Cache->>Ping: bingo()
    MR->>Ping: stop()
    Ping->>Strat: PUB_SIG (buf=null 脉冲)
    Strat->>Cache: 读 signal_.value
    Strat->>Strat: update_signal 加权
```

### 4.9 常见「没因子」的原因

| 现象 | 可能原因 |
|------|----------|
| 一直无 `PUB_SIG` | 窗口未满（`len` 秒内 tick 不够或时间跨度不够） |
| WARN `in error state, ignore mkt data` | 某路行情订阅被 Md 拒绝（`kError`），另一路的 tick 不再计算；每个 `calc` 只提示一次 |
| `ACK_SIG` 失败 | `signals.conf` 非法（缺 `port`、`var` / `field` / `calc` / `pwr` / `mode` 不认识、`rel` 没有 `dep`、缺 `ticksize` 等，ERROR 日志写明哪一项），或 `symbol_list` 映射不到合约，或 Md 拒绝订阅该合约 |
| 本地收到脉冲但 value 是 NaN | 算法预热中，或该 tick 被跳过（无效行情） |
| `rel` 类信号一直不发布 | `dep` 合约行情未 ACK 或未收到 tick |

（上表亦见 [§12 局限与注意点](#12-局限与注意点)。）

`SUB_SYM` + `is_local`：本地行情订阅时 Md 侧 receptor 换为 `md_cacher_t`，每条 tick 写完缓存后向策略发 **空 `PUB_MKT`** 脉冲（见 `signal_server_t::sub_sym`、`md_cacher_t::recv`）。

### 4.10 锁与回调

整条链路的规则：**持锁只改账本，回调一律放锁后做**。策略的 `recv` 通常全程持自己的锁（`regression_t`），又会在回调里订阅、退订，所以 Ss 这一侧不能拿着锁去回调策略，也不能在回调策略时还要等策略可能持有的锁。

| 对象 | 锁 | 持锁期间做什么 | 放锁后做什么 |
|------|----|----------------|--------------|
| `signal_server_t` | `mutex_` | 改 `signal2calc_`、`contract2mapreducer_`、各 receptor 的 merger / pinger / wrapper 表；`calc->add` / `map_reducer->add` / `del` 只登记 | 回 `ACK_SIG` / `ACK_MKT`、向 Md 发 `SUB_MKT` / `UNS_MKT`、回 `AKU_SIG`（`run_deferred`） |
| `map_reducer_t` | state 锁 | 订阅者表（写时复制快照）、ACK 状态 | — |
| `map_reducer_t` | dispatch 锁（递归） | 串行化一次次分发、线程池增减；`add` / `del` 不拿 | 分发本身在 dispatch 锁里、state 锁外，按快照回调 |
| `calc_t` | `mutex_` | 状态、算法、下游表；`PUB_SIG` 交给 merger / cacher（它们只改自己的缓存） | `ACK_SIG` |
| `merger_t` | `mutex_` | 合并链 | 最外层 `stop` 把链换出来后交给策略 |
| `cacher_t` / `pinger_t` | 无锁（seqlock / 原子量） | — | `pinger_t::stop` 通知策略 |

代价：`UNS_SIG` 返回（策略收到 `AKU_SIG`）时，另一条行情线程上已经开始的那一次分发仍可能再送来一次 `PUB_SIG`；之后不会再有。

---

## 5. `SUB_SIG`：本地（local）与远程（remote）

`subscription_signal_t` 关键字段：`subscription.name`（`signals.conf` 键名）、`is_local`（策略侧默认 `true`，见 [`subscriber_t.cpp`](../pricer/strategy/subscriber_t.cpp)）。

接线与 tick 路径的代码级说明见 **§3.1**（`add_signal` 接线）、**§4.4–§4.5**（本地 cacher/pinger vs 远程 merger）、**§4.8**（时序图）。

| 维度 | 本地 `is_local=true` | 远程 `is_local=false` |
|------|---------------------|----------------------|
| wrapper | `cacher_t` + `pinger_t` | `merger_t` |
| batcher | `pinger_t` | `merger_t` |
| 策略收到的 `PUB_SIG` | `buf=null` 脉冲，读 cacher | protobuf `signal_t`，可含 `more` 链 |
| 典型场景 | `regression_t` 同进程策略 | `SignalDumper`、跨进程调试、`demo_signal_factor_print` |

对比表与常见误解见 **[SENDER_RECEPTOR.md §本地 vs 远程](../../../docs/SENDER_RECEPTOR.md#本地-vs-远程订阅)**。

---

## 6. `signals.conf` 字段

文件为 JSON 对象：**键 = 信号名**，值 = 参数对象。加载示例：

```python
conf.add("signal", ploutus_env.config_path("signals.conf"))
```

参考实现：[`signal_parser_t`](../utils/signal_parser_t.cpp)；示例：[`config/signals.conf`](../../../config/signals.conf)。字段详解见 [CONFIG.md](../../../docs/CONFIG.md)。

### 6.1 解析器使用的字段

| 字段 | 必填 | 说明 |
|------|------|------|
| `port` | 是 | 品种端口名，须在 `symbol_list.conf` 中存在（如 `rb` → `rb1705`） |
| `var` | 是 | 算法类型，见 §7 |
| `len` | 视类型 | 窗口长度，单位为 **秒**（`datum_t` 按交易所时间戳滚动） |
| `calc` | 视类型 | `bv`：`RATIO` / `DIFF`；`tv`：`TYPE` / `PXDIFF` |
| `pwr` | 视类型 | `LINEAR` / `SQRT` / `LOG`；`rel` 固定走 log；`tv`+`PXDIFF` 时指定变换 |
| `mode` | 视类型 | `SELF` / `SHIFT` / `AVG`（窗口后处理） |
| `field` | 视类型 | `lastprice` / `mid`（`return`、`vi`、`wd`、`ts`） |
| `dep` | 否 | 第二合约端口（`rel` 等）；会再挂一条 `map_reducer` |
| `beta` | `rel` | 对冲系数 |
| `std` | `vi` | 波动率估计窗口（秒） |

校验：`signal_parser_t::is_valid` 检查 `port`/`dep` 能否解析到合约，以及 `var` 是否在支持列表内。

### 6.2 示例条目

```json
{
    "rb_bv_DIFF_LINEAR_SHIFT_1s": {
        "name": "rb_bv_DIFF_LINEAR_SHIFT_1s",
        "port": "rb",
        "var": "bv",
        "calc": "DIFF",
        "pwr": "LINEAR",
        "mode": "SHIFT",
        "len": 1,
        "type": "src"
    },
    "rb_tv_TYPE_5s": {
        "name": "rb_tv_TYPE_5s",
        "port": "rb",
        "var": "tv",
        "calc": "TYPE",
        "len": 5,
        "type": "src"
    }
}
```

`name` 与顶层键保持一致即可；**`type`（如 `src`）仅作文档习惯，当前 `signal_parser_t` 不读取**。信号名命名惯例：`{port}_{var}_{calc}_{pwr}_{mode}_{len}s`（可选段按算法省略）；**参数以 JSON 字段为准，不是从名字解析**。

### 6.3 `symbol_list.conf`（合约映射）

`port` 须在 `symbol_list.conf` 中存在；解析器通过 `symbol_parser_t` 映射到实际合约与 tick 参数。示例：[`config/symbol_list.conf`](../../../config/symbol_list.conf)

```json
{
    "rb": {
        "symbol": "rb",
        "contract": "rb1705",
        "ticksize": 1,
        "multiplier": 10,
        "commission": 0.0001,
        "mode": "percentage"
    }
}
```

| 字段 | 用途 |
|------|------|
| `contract` | `port: "rb"` → 实际订阅 `rb1705` |
| `ticksize` | 算法归一化（如 `bv` 量差除以 spread tick） |
| `multiplier` | `tv` 等成交量加权因子 |

字段详解见 [CONFIG.md](../../../docs/CONFIG.md) § symbol_list。

### 6.4 `strategy_info.conf`（策略侧引用）

因子 **计算** 与 **使用** 分离：`signals.conf` 定义如何算，`strategy_info.conf` 的 `signals` 段定义 `{因子名: 系数}`。示例 smoke 策略：[`strategy_info.conf`](../../../config/strategy_info.conf)

```json
"signals": {
    "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
    "rb_tv_TYPE_5s": 0.3
}
```

策略初始化时 `regression_t::init_signal` 读取该 map 并对每个键 `subscribe_signal`；系数在 `update_signal` 中加权求和。`model_type: delta` 时组合值直接当 `signal_value`；非 delta 时按 `exp(raw/1000)` 转为 tick 单位预期收益（见 §9）。

---

## 7. 算法类型（`var`）

由 `algorithm_factory_t::create` 分派；时间窗口均为 **`len` 秒**。12 种 `var` 公式、`calc`/`pwr`/`mode` 变换与配置组合见 **[algorithm/README.md](algorithm/README.md)**（权威）；零基础逐步演算见 [SIGNAL_LEARNING.md](../../../docs/SIGNAL_LEARNING.md)。

**注意**：`DIFF_LINEAR` = `calc=DIFF` + `pwr=LINEAR`（命名惯例，非单独枚举）。**`BAR` 不是** `signals.conf` 的 `mode`——`BAR_INTERVAL`、`VOLUME_BAR` 等是 **`pricer_type` 下单逻辑**（[E2E_PIPELINE §阶段 2](../../../docs/E2E_PIPELINE.md#阶段-2k-线策略侧非-signal-server)），与 Signal Server 因子并行、无 bar-close 触发。配置校验用 [`list_signals_conf.py`](../../examples/python/tools/list_signals_conf.py)。

---

## 8. 触发时机

| 事件 | 是否重算 / 发布因子 |
|------|---------------------|
| **每条有效 tick（`PUB_MKT`）** | 是，主路径 |
| **窗口未填满（`datum_t::is_ready()==false`）** | `process` 运行但不 `PUB_SIG` |
| **`port`/`dep` 未全部 ACK** | 不算、不发布 |
| **无效行情**（`protobuf::is_valid` 失败） | 跳过 |
| **K 线收盘 / bar close** | Signal Server **不**按 bar 触发；bar 在 pricer 层 |
| **bridge 预录路径** | 不重算，直接读 `market_update` 内 `signals[]` |

时间窗口由 **`len` 秒 + 交易所时间戳** 决定（`datum_t`）：

```143:154:src/core/signal/algorithm/datum_t.h
                    void check_ready()
                    {
                        if ((back().time - front().time) >= nanos_)
                        {
                            ready_ = true;
                        }
                    }
```

`len=1` 表示首尾 tick 交易所时间差 ≥ 1 秒后算法才 `is_ready`。

---

## 9. 策略如何消费因子

`regression_t::init_signal` 从 `strategy_info.conf` 的 `signals` map 对每个因子 `subscribe_signal`（`is_local=true`）；`PUB_SIG` 触发 `update_signal` 加权求和（`model_type: delta` 与非 delta 变换见源码 [`regression_t.cpp`](../pricer/strategy/regression_t.cpp)）。订阅接线与 tick 到策略的完整路径见 **§3.1**、**§4.6**。

**因子 → 下单决策**（阈值、`tgt_px`、`exec_mode`、手数、smoke 数字例）见 **[SIGNAL_TO_ORDER.md](../../../docs/SIGNAL_TO_ORDER.md)**；`pricer_type` 列表见 [pricer/strategy/README.md](../pricer/strategy/README.md)。

---

## 10. Python 与 C++ 两条路径

| 维度 | 路径 A：实时算因子 | 路径 B：预录因子 + bridge |
|------|-------------------|---------------------------|
| **入口** | [`run_factor_replay.py`](../../examples/python/backtest/run_factor_replay.py) | [`dump_market_update.py`](../../examples/python/backtest/dump_market_update.py) → `run_factor_backtest.py` |
| **行情** | `MdReplayer` 读 `.new` tick 文件 | `RegressionFast` 读 `*.market_update` |
| **因子来源** | `mkt.Ss(md)` → 完整 `signal_server_t` + `calc_t` | `bridge::regression_fast_t::ss_t` 读文件内 `signals[]` |
| **是否调用 algorithm** | 是 | 否（仅更新 `name2signal_` map） |
| **multithread** | 回放建议 `False` | N/A |
| **典型用途** | 单次回放验证、路径 A 回测 | 批量回测、因子与 tick 对齐落盘 |

路径 A 组装（与 C++ 等价）：

```57:61:src/examples/python/backtest/run_factor_replay.py
    td = mkt.TdRander(pass_rate=PASS_RATE)
    md = mkt.MdReplayer([TICK_FILE])
    ss = mkt.Ss(md, multithread=False)
    ts = mkt.Ts(td)
    strat = prc.Strategy(STRATEGY_NAME, TRADING_DAY, ts, ss)
```

Bridge `ss_t` 在读到 `market_update` 时直接赋值预录因子：

```260:270:src/core/backtest/bridge/regression_fast_t.cpp
            for (int i = 0; i < update.signals_size(); i++)
            {
                if (sub_signal_.find(update.signals(i).name())!=sub_signal_.end())
                {
                    name2signal_[update.signals(i).name()].value = update.signals(i).value();
                    name2signal_[update.signals(i).name()].time = md_time;
                    // ...
                }
            }
```

**实盘**：`md_exchange`（ZMQ 等）替代 `MdReplayer`，Signal Server 接口不变。完整对比见 [BACKTEST.md](../../../docs/BACKTEST.md)、[bridge/README.md](../backtest/bridge/README.md)。

---

## 11. 示例：`rb_bv_DIFF_LINEAR_SHIFT_1s` 从配置到数值

`bv` + `DIFF` + `LINEAR` + `SHIFT` + `len=1` 的逐步演算（含 tick 中间量与单测数据）见 **[SIGNAL_LEARNING.md](../../../docs/SIGNAL_LEARNING.md)**；工厂分派与 `bv_t` 源码见 [algorithm/README.md §bv](algorithm/README.md)。smoke 策略如何消费该因子见 [SIGNAL_TO_ORDER.md](../../../docs/SIGNAL_TO_ORDER.md)。

---

## 12. 局限与注意点

排障速查见 **§4.9**。

1. **配置与命名**：`type`、`name` 字段不参与校验；改 JSON 字段才生效，勿只改名字字符串。
2. **非法组合**：`var` / `field` / `calc` / `pwr` / `mode` 不认识、`rel` 没有 `dep`、用到的 `ticksize` / `multiplier` 缺失时，`SUB_SIG` 回拒绝的 `ACK_SIG`，ERROR 日志写明哪一项（`algorithm_factory_t::is_supported`）；用 `list_signals_conf.py` 先验 port/var。
3. **时间语义**：窗口按 **交易所时间戳** 秒计，与本地 `dataserver` 时间无关（除非策略设 `signal_time` 非 exchange）。
4. **本地 `PUB_SIG`**：`msg.buf == nullptr` 只是同步脉冲，数值在 `cacher_t` 的 struct 里；勿在 remote 路径假设同样行为。
5. **多线程回放**：`multithread=True` 可能与单线程 `MdReplayer` 竞态；回放/落盘应 `False`。
6. **依赖双合约**：`rel` 等需 `port` 与 `dep` 都 ACK 后才开始发布。
7. **BAR 与因子分离**：K 线、volume bar 属于 pricer；Signal Server 无 bar-close 触发。
8. **路径 B 一致性**：bridge 回测的因子必须与 dump 时 Signal Server 版本/配置一致，否则系数失效。
9. **spread tick 估计**：`bv_t` 用 `sqrt(ask-bid)` 而非固定 `ticksize`，极端窄 spread 时行为需自行评估。

---

## 13. `PUB_SIG` 与 protobuf `signal_t`

消息类型码（[`msg_t.h`](../protobuf/msg_t.h)）：`SUB_SIG=0x2000`，`ACK_SIG=0x2001`，`PUB_SIG=0x2002`。协议总览见 [PROTOBUF.md](../../../docs/PROTOBUF.md)。

远程路径 payload：[`signal_t.proto`](../protobuf/signal_t.proto)

| 字段 | 说明 |
|------|------|
| `name` | 信号名 |
| `value` | 因子值（未就绪时不发布） |
| `is_ready` | 预留，计算路径主要用 ACK 门控 |
| `time` | 交易所时间戳（纳秒） |
| `local_time` | 数据服务时间戳 |
| `contract` | 触发计算的合约 |
| `more` | 同 tick 下一因子（`merger_t` 链表） |

本地 ACK 路径使用 [`signal_t.h`](signal_t.h) 中的 **非 protobuf** `ploutus::signal::signal_t`（含 `is_accept`），与 `subscription_result_t` 区分。

落盘：[`signal_dumper_t`](../pricer/strategy/signal_dumper_t.h) 将 tick 与因子写入 `market_update_t`（见 [BACKTEST.md](../../../docs/BACKTEST.md) 路径 B）。

---

## 14. 多线程选项（`multithread`）

`signal_server_t::new_signal_server(md, multithread)` 将标志传入 `map_reducer_t::new_map_reducer`：

| `multithread` | `map_reducer_t` 实现 | 行为 |
|---------------|----------------------|------|
| `true` | `parallel_dispatcher_t` + `lf_thread_pool` | 各 calc 并行处理 `PUB_MKT`，线程数随订阅者增长到硬件线程数；每批用计数门闩等全部做完（订阅者抛异常也计数，只记日志）再 `end_batch` |
| `false`（C++ 默认） | `inline_dispatcher_t` | 在调用线程依次分发 |

Python：`mkt.Ss(md, multithread=True)`（[`mkt.py`](../../python/scripts/mkt.py)）。

**回放 / 回测建议 `multithread=False`**，避免与 `MdReplayer` 单线程推进竞态，例如：

- `src/examples/python/backtest/run_factor_replay.py`
- `src/examples/python/backtest/dump_market_update.py`
- `src/examples/cpp/live/demo_live_trading_system.cpp`
- 本目录 §16 全部 `demo_signal_*`

实盘高并发、多因子同合约时可保持默认 `True`。

---

## 15. 构建

本目录全部 `.cpp` 编入 **`ploutus_core`** 静态库（[`src/core/CMakeLists.txt`](../CMakeLists.txt)）：

```
signal/signal_server_t.cpp
signal/map_reducer_t.cpp
signal/calc_t.cpp
signal/merger_t.cpp
signal/pinger_t.cpp
signal/cacher_t.cpp
signal/algorithm_factory_t.cpp
signal/algorithm/*.cpp
```

| 产物 | 说明 |
|------|------|
| `libc_mod.so` | `src/python/mkt.cpp` 导出 `new_signal_server` → `mkt.Ss` |
| `cpp_demos`（**37** 个 `demo_*`） | 含 `demo_signal_*` 三例、`demo_list_signals_conf`、`demo_dump_market_update`、`demo_bar_factor`；见 [src/examples/cpp/README.md](../../../src/examples/cpp/README.md) |

```bash
bash scripts/build-replay.sh          # 核心 + CTP，默认 OFF ZMQ/AMQP；开启 C++ 示例
cmake --build build --target cpp_demos -j   # 或单个 demo_* 目标
```

依赖与仓库默认一致：**vendored thirdparty**（protobuf 2.6.1、simdjson 5.4.1 等；`build-centos7.sh` 自动 `fetch-vendor` 缺失树，见根 [README.md](../../../README.md) § 依赖说明）。C++ demo 在 `src/examples/cpp/backtest/`，链接 `ploutus_backtest`（带上 `ploutus_core`）+ `protobuf::libprotobuf`。

单测库：`bash scripts/build-ut.sh` → `build-ut/ploutus/ut`（见 [tests/README.md](../../../tests/README.md)）。

---

## 16. 使用示例（Signal 七步）

与 Trade Server / Strategy 绑定的端到端示例见 [BACKTEST.md](../../../docs/BACKTEST.md)；下表突出 **Signal Server / signals.conf** 本身。推荐顺序与 [LEARNING.md — Phase 3 §9](../../../docs/LEARNING.md#phase-3跑通一个-example推荐路径) 一致（概念阅读见 [Phase 2 §4](../../../docs/LEARNING.md#phase-2核心概念消息服务适配器)）。

| 步骤 | 脚本 / 可执行文件 | 说明 |
|------|-------------------|------|
| 1 | [`list_signals_conf.py`](../../examples/python/tools/list_signals_conf.py) / [`demo_list_signals_conf`](../../examples/cpp/tools/demo_list_signals_conf.cpp) | 校验 `signals.conf` 与 `symbol_list.conf`，不启动 Signal Server |
| 2 | [`generate_replay_sample.py`](../../examples/python/backtest/generate_replay_sample.py) | 生成 `replayed_futures/rb20161111.new`（与 `signals.conf` 的 `port: rb` 对齐） |
| 3 | [`demo_signal_single_factor`](../../examples/cpp/backtest/demo_signal_single_factor.cpp) | C++：单因子远程 `SUB_SIG`，最小 stdout（`PLOUTUS_SIGNAL_NAME`） |
| 4 | [`demo_signal_factor_print`](../../examples/cpp/backtest/demo_signal_factor_print.cpp) | C++：回放 tick，远程 `SUB_SIG`，stdout 打印 `PUB_SIG`（`merger_t` 链） |
| 5 | [`demo_signal_local_sub`](../../examples/cpp/backtest/demo_signal_local_sub.cpp) | C++：本地 `SUB_SIG` + `pinger_t` 空脉冲，对比 remote 路径 |
| 6 | [`dump_market_update.py`](../../examples/python/backtest/dump_market_update.py) / [`demo_dump_market_update`](../../examples/cpp/backtest/demo_dump_market_update.cpp) | tick → Signal Server → `SignalDumper` → `*.market_update` |
| 7 | [`print_market_update_factors.py`](../../examples/python/backtest/print_market_update_factors.py) / [`demo_print_market_update_factors`](../../examples/cpp/backtest/demo_print_market_update_factors.cpp) | 只读查看录播文件中的因子字段 |

**延伸（Phase 4 pricer）**：[`demo_bar_factor`](../../examples/cpp/backtest/demo_bar_factor.cpp) — 同一 tick 流上并行 `update_bar_data` 时间 K 线与 Signal Server 因子（`rb_tv` / `rb_bv`）；见 [examples/cpp/README.md § demo_bar_factor](../../../src/examples/cpp/README.md#demo--k-线--因子demo_bar_factor)。

```bash
# 1 — 配置检查（exit 0 = 全部 signal 条目合法）
bash scripts/run-ploutus.sh python2 src/examples/python/tools/list_signals_conf.py

# 2 — 录播小样（缺文件时 dump / C++ demo 也会尝试生成）
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py

# 构建 signal 相关 C++ demo
bash scripts/build-replay.sh
cmake --build build --target demo_list_signals_conf demo_signal_single_factor \
  demo_signal_factor_print demo_signal_local_sub demo_dump_market_update \
  demo_print_market_update_factors demo_bar_factor -j

# 3 — 单因子（multithread=false）
./build/ploutus/demo_signal_single_factor

# 4 — 全量远程因子链
./build/ploutus/demo_signal_factor_print

# 5 — 本地 SUB_SIG + pinger 脉冲
./build/ploutus/demo_signal_local_sub

# 6 — Python 或 C++ 落盘
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/dump_market_update.py
./build/ploutus/demo_dump_market_update

# 7 — 只读查看因子
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/print_market_update_factors.py
# 可选：PLOUTUS_PRINT_MAX_ROWS=50 bash scripts/run-ploutus.sh python2 src/examples/python/backtest/print_market_update_factors.py
./build/ploutus/demo_print_market_update_factors

# 延伸 — K 线 + 因子（可选 PLOUTUS_BAR_SIZE_SEC / PLOUTUS_BAR_SESSION_START）
./build/ploutus/demo_bar_factor
```

环境变量索引（`PLOUTUS_SIGNAL_NAME`、`PLOUTUS_PRINT_MAX_ROWS` 等）：[examples/cpp/README.md § 环境变量](../../../src/examples/cpp/README.md)。

---

## 17. 测试与相关文档

| 资源 | 说明 |
|------|------|
| [`tests/signal/ss_test.cpp`](../../../tests/signal/ss_test.cpp) | 本地 `SUB_SIG` / `SUB_SYM`、pinger 脉冲；`fake_receiver_t` **拷贝** cacher 内 `signal_t` 到自有 storage（避免悬空指针） |
| [`tests/signal/bv_test.cpp`](../../../tests/signal/bv_test.cpp) | BV 因子算法单元测试 |
| [`tests/utils/signal_parser_test.cpp`](../../../tests/utils/signal_parser_test.cpp) | `signals.conf` JSON 解析 |
| [`tests/README.md`](../../../tests/README.md) | `./ut "[ss]"`、`./ut "[md_cacher]"`；全量用例见该文件「用例规模」 |
| [algorithm/README.md](algorithm/README.md) | **12 种因子算法**（`bv`/`tv`/`rel` 等）公式、配置字段与示例 |
| [BACKTEST.md](../../../docs/BACKTEST.md) | 路径 A/B、录播格式、`SignalDumper` 工作流（权威，勿复制全文） |
| [CONFIG.md](../../../docs/CONFIG.md) | 四类 JSON 配置 |
| [MODULES.md](../../../docs/MODULES.md) | Ss 术语与缩写 |
| [LEARNING.md — Phase 2 §4](../../../docs/LEARNING.md#phase-2核心概念消息服务适配器) | Signal Server 在 tick 路径中的位置 |
| [LEARNING.md — Phase 3 §9](../../../docs/LEARNING.md#phase-3跑通一个-example推荐路径) | Signal 七步动手顺序 |
| [LEARNING.md — Phase 4](../../../docs/LEARNING.md#phase-4策略层-pricer--regression) | pricer 层、`demo_bar_factor` |
| [src/examples/README.md](../../../src/examples/README.md) | Python/C++ 示例总索引 |
| [src/examples/cpp/README.md](../../../src/examples/cpp/README.md) | **37** 个 `demo_*` 对照表 |
| [bridge/README.md](../backtest/bridge/README.md) | bridge `ss_t` 与本地订阅语义 |
| [pricer/strategy/README.md](../pricer/strategy/README.md) | `regression_t`、`subscriber_t` 本地订阅 |
| [pricer/README.md](../pricer/README.md) | tick/bar、`SignalDumper`、与 Signal Server 连接 |
| [src/core/README.md](../README.md) | ploutus 核心总览（`signal/` 节） |
| [CONTRIBUTING.md](../../../docs/CONTRIBUTING.md) | Minimal / Replay 构建选项 |

```bash
cd build-ut/ploutus && ./ut "[ss]"
# 解析器：
./ut "[signal_parser]"
```

---

## 18. 选型建议

与 §12 局限互补；场景速查：

| 场景 | 建议 |
|------|------|
| 策略 / bridge 同进程读因子 | `SUB_SIG` **`is_local=true`** + 读 cacher；勿依赖空脉冲里的 buf |
| Python 调试、打印因子链 | 远程 `SUB_SIG`，监听 protobuf `PUB_SIG`（含 `more`） |
| 录播 + 批量回测 | 路径 B：`dump_market_update` → `RegressionFast`（因子预录在文件内） |
| 单次回放实时算因子 | 路径 A：`run_factor_replay` + `multithread=False` |
| tick 上同时看 bar 与因子 | `demo_bar_factor`（pricer bar + Signal Server 并行） |
