# Protobuf 消息与 `msg_t` 协议

ploutus 全链路（Md / Td / Ss / Ts / 中间件 / Python）共用 **`msg_t` 信封 + Protobuf payload**：C++ 侧 [`msg_t.h`](../src/core/protobuf/msg_t.h) 定义 `type` 枚举；业务体定义在 [`src/core/protobuf/*.proto`](../src/core/protobuf/)。

Python 生成代码：`build/ploutus/ploutus/protobuf/*_pb2.py`（构建时由 proto 生成）。

---

## 信封：`msg_t`

```cpp
struct msg_t {
    enum { SUB_MKT = 0x0000, PLC_ORD = 0x1000, SUB_SIG = 0x2000, ... } type;
    void * buf;  // 指向已序列化的 protobuf 或内部缓冲
};
```

调用约定：**`sender_i::send(msg_t, receptor_i*)`**；对端通过 **`receptor_i::recv(msg_t)`** 回调。概念导读（本地/远程订阅、tick 到策略）见 [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md)；头文件见 [`sender_i.h`](../src/core/interface/sender_i.h)、[`core/README.md`](../src/core/README.md)。

---

## 类型码分区

| 区间 | 子系统 | 说明 |
|------|--------|------|
| `0x0000`–`0x0004` | **Md** 行情 | 订阅 / 推送 / 退订 |
| `0x1000`–`0x1011` | **Td** 交易 | 下单、撤单、回报、查询 |
| `0x2000`–`0x2006` | **Ss** 信号 | 因子订阅与推送 |
| `0x3000`– | **Ts** 策略 | `SUB_STR` / `ACK_STR` 在 `msg_t.h` 中 **尚未启用** |

---

## Md（行情）

| `msg_t.type` | payload（protobuf） | 方向 | 说明 |
|--------------|---------------------|------|------|
| `SUB_MKT` | `subscription_t` | 客户端 → Md | 订阅合约 |
| `ACK_MKT` | — | Md → 客户端 | 订阅确认 |
| `PUB_MKT` | `market_data_t` | Md → 客户端 | tick / 深度 |
| `UNS_MKT` | `subscription_t` | 退订 | |
| `AKU_MKT` | — | 退订确认 | |

Proto：[`market_data_t.proto`](../src/core/protobuf/market_data_t.proto)、[`subscription_t.proto`](../src/core/protobuf/subscription_t.proto)。

录播文件格式：**4 字节小端长度 + `market_data_t` 序列化**（`MdReplayer`）。见 [BACKTEST.md §8](BACKTEST.md#8-自备真实数据)、[CONFIG.md](CONFIG.md)。

---

## Td（交易）

| `msg_t.type` | payload | 说明 |
|--------------|---------|------|
| `PLC_ORD` | `place_order_t` | 下单 |
| `BAT_PLC_ORD` | `batch_place_order_t` | 批量下单（FTDC 柜台逐笔按 `PLC_ORD` 发，各自回报） |
| `ABT_ORD` | `cancel_order_t` | 按 `local_id` 撤单 |
| `EXT_ABT` | `cancel_order_t` | 按 `exchange_id` 撤单 |
| `ORD_STS` | `order_result_t` | 委托/成交回报 |
| `QUE_ORD` | `query_order_t` | 查询请求 |
| `DEPTH_STS` | `query_depth_result` | 深度查询结果 |
| `INSTR_STS` | `query_instrument_result` | 合约信息 |
| `COMIS_STS` | `query_commission_result` | 手续费 |
| `POS_STS` | `query_position_t` | 持仓 |
| `PLCORD_STS` | `query_placeorder_t` | 在途单 |
| `CUSCAP_STS` | `query_customercapital_t` | 资金；CTP 另填 `currMargin`、`commission`、`close_profit`（平仓盈亏）、`position_profit`（持仓盈亏），Ts 用后两项和手续费算当日盈亏 |
| `MONEY_TRANS_ORD` | — | 证券资金划转（股票） |
| `PRC_LMT` | `price_limit_t` | 当日涨跌停（`contract` / `max_price` / `min_price`）：策略的 `order_handler_t` 发单前发现行情里的涨跌停和上次发的不同就发给 Ts，Ts 规则链据此拒掉界外价格；`self_trader_t` 原样转给下游 Ts |
| `TD_SESSION` | `td_session_t` | 柜台连接状态：`DISCONNECTED` / `CONNECTED` / `LOGGED_IN` / `LOGIN_FAILED`，带 `code`（断开原因 / 错误码）和 `trading_day`（最近一次登录时柜台给的交易日，CTP `TradingDay`；Ts 按它给订单流水命名）。Td → Ts → 下过单的策略，见 [TRADE_SERVER.md § 柜台连接状态](TRADE_SERVER.md#柜台连接状态) |

Proto：[`order_t.proto`](../src/core/protobuf/order_t.proto)、[`query_t.proto`](../src/core/protobuf/query_t.proto)。

> **QUERY 并非所有 TD 通用**。各柜台 `query_order_t.kind` 支持矩阵见 [VENDOR_SDK.md § 查询](VENDOR_SDK.md#查询query_t与持仓--资金)。

### Python `PricerX.place_order`（直连 Td）

`prc.PricerX`（C++ `callback_pricer_t`）**不经 Trade Server**，直接 `PLC_ORD` 到 Td。实现：[`prc.py`](../src/python/scripts/prc.py) → `cb_place_order`（[`prc.cpp`](../src/python/prc.cpp)）。示例：[`test_ctp.py`](../src/examples/python/live/test_ctp.py)。经 Ts 的策略下单见 [TRADE_SERVER.md](TRADE_SERVER.md)、[SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)。

```python
place_order(contract, price, volume, is_open, is_ioc, is_etf, logical_id=0, direction=5)
```

| 参数 | 类型 | 含义 |
|------|------|------|
| `contract` | str | 合约代码（如 `ag2610`） |
| `price` | float | 限价 |
| `volume` | int | **手数带符号：正=买，负=卖**。发给 CTP 时用绝对值写入 `VolumeTotalOriginal` |
| `is_open` | bool | 仅当 `direction==NONE`(5) 时生效：`True`→`OPEN`，`False`→`CLOSE_TODAY` |
| `is_ioc` | bool | `True`→IOC（立即成交剩余撤销），`False`→GFD（当日有效） |
| `is_etf` | bool | `True`→ETF 单，期货用 `False`（`NORMAL`） |
| `logical_id` | int | 策略侧逻辑单号，原样出现在 `order_result_t.logical_id`（经 Ts 下单时每条回报都带）；**柜台不认，不能用来撤单**。C++ 策略由 `order_handler_t` 自动分配，用来认领第一条回报 |
| `direction` | int | 开平枚举，默认 `5`（`NONE`）才看 `is_open`。见下表 |

`place_order_t.direction_t`（开平，**不是买卖**）：

| 值 | 名 | CTP `CombOffsetFlag` |
|----|----|----------------------|
| 0 | `OPEN` | 开仓 |
| 1 | `CLOSE` | 平仓（上期所可能平昨，今仓慎用） |
| 2 | `CLOSE_TODAY` | 平今 |
| 3 | `CLOSE_YESTERDAY` | 平昨 |
| 5 | `NONE` | 由 `is_open` 推导 |

买卖由 **`volume` 正负** 映射为 CTP `Direction`（`'0'` 买 / `'1'` 卖）。CTP 原生报单没有负数手数，这是 ploutus 的约定。

常见组合（上期所银，IOC 开/平）：

```python
# 买开 6
test.place_order("ag2610", 16152, 6, True, True, False, 14102)
# 卖平今 6（反手第一腿；限价须能碰到买一，否则 IOC 全撤）
test.place_order("ag2610", 16000, -6, False, True, False, 14103)
# 卖开 6（反手第二腿）
test.place_order("ag2610", 16000, -6, True, True, False, 14104)
# 显式平今
test.place_order("ag2610", 16000, -6, False, True, False, 14103, 2)
```

### 回报 `order_result_t` 与三个单号

`PricerX.recv` 收到的委托回报是 `order_result_t`（`ORD_STS`）。

| 字段 | 谁生成 | 用途 |
|------|--------|------|
| `logical_id` | 下单参数 | 策略自己对账；**不能**传给 `cancel_order` |
| `local_id` | Td 自增，写入 CTP **`OrderRef`**（`char[13]`，左补空格；登录 `MaxOrderRef` 为起点） | **按引用撤单**：`cancel_order(local_id)` |
| `exchange_id` | 交易所 **`OrderSysID`**（`char[21]`，上期所常 12 位左补空格） | 按系统号撤单；比对须与柜台原串一致 |

CTP 结构见 SDK `CThostFtdcInputOrderField` / `CThostFtdcOrderField`（`OrderRef`、`Direction`、`CombOffsetFlag`、`VolumeTotalOriginal`、`OrderSysID`）。空格是定长 `char[]` 填充，不是业务单号的一部分；`local_id` 已解析成整数，`exchange_id` 目前原样保留。

`reason`（`order_result_t.reject_reason_t`，Ts 拒单时填）：

| 值 | 名 | 来源 |
|----|----|------|
| 1 | `EXCEED_MARGIN` | 保证金规则 |
| 2 | `EXCEED_MAX_POS` | 持仓上限规则 |
| 3 | `SELF_TRADE` | 自成交规则 |
| 4 | `EXCEED_PRICE_LIMIT` | 涨跌停规则 |
| 5 | `POSITION_MISMATCH` | 开平方向规则：可平量不够 |
| 6 | `POSITION_NOT_READY` | 初始持仓快照未就绪，拒开仓 |
| 7 | `EXCEED_ORDER_LIMIT` | 账户关卡：该合约本交易日报单笔数到上限 |
| 8 | `EXCEED_CANCEL_LIMIT` | 账户关卡：该合约本交易日撤单笔数到上限（撤单本身不拦） |
| 9 | `TRADING_HALTED` | 账户关卡：已停止交易（人工或当日亏损熔断），只接受纯平仓 |
| 10 | `TD_DISCONNECTED` | 柜台未登录（断线或重连登录中） |

其它常用回报字段：`status`（`NEW` 本地已发 / `ACCEPT` 已有系统号 / `FILLED` `PARTIAL` `CANCEL` `REJECT`）、`done`（本单是否结束）、`target_px`/`target_vo`（原委托限价与带符号量）、`remain_volume`/`filled_volume`/`cancel_volume`。`status` 由适配器根据 CTP `OrderStatus` / `OrderSubmitStatus` / `OnRtnTrade` 映射；成功 `OnRspOrderInsert` 默认不推（仅拒单推 `REJECT`）。

`cancel_order(local_id, exchange_id='')`：空 `exchange_id` 时按 `local_id`（`ABT_ORD`）查内部表再带上已保存的 `OrderSysID` 去撤。

---

## Ss（信号）

| `msg_t.type` | payload | 说明 |
|--------------|---------|------|
| `SUB_SIG` | `subscription_t`（因子名） | 订阅因子 |
| `ACK_SIG` | — | 确认 |
| `PUB_SIG` | `signal_t` / 更新 | 因子值推送 |
| `SUB_SYM` | — | 订阅 symbol（同时 ack/pub mkt） |
| `UNS_SIG` / `AKU_SIG` / `UNS_SYM` | — | 退订 |

Proto：[`signal_t.proto`](../src/core/protobuf/signal_t.proto)、[`signal_update_t.proto`](../src/core/protobuf/signal_update_t.proto)、[`market_update_t.proto`](../src/core/protobuf/market_update_t.proto)（路径 B 落盘）。

因子定义来自 **`signals.conf`**，见 [CONFIG.md](CONFIG.md)、[signal/README.md](../src/core/signal/README.md)、[algorithm/README.md](../src/core/signal/algorithm/README.md)。

---

## 典型链路（简图）

```mermaid
sequenceDiagram
    participant Strat as Strategy / Pricer
    participant Ts as trade_server_t
    participant Td as td_exchange
    participant Ss as signal_server_t
    participant Md as md_exchange

    Strat->>Ts: PLC_ORD (place_order_t)
    Ts->>Td: PLC_ORD
    Td-->>Ts: ORD_STS (order_result_t)
    Ts-->>Strat: ORD_STS

    Strat->>Ss: SUB_SIG
    Ss->>Md: SUB_MKT
    Md-->>Ss: PUB_MKT (market_data_t)
    Ss-->>Strat: PUB_SIG (signal_t)
```

回放场景：用 `MdReplayer` 替代 `md_exchange`，仍发送 `PUB_MKT`。

---

## Python 侧

- **`ctypes`**：`mkt.py` / `prc.py` 通过 `libc_mod.so` 传递 `msg_t`，不直接解析多数 payload。
- **Protobuf**：调试、落盘解析时使用 `from ploutus.protobuf.market_data_t_pb2 import market_data_t` 等（见 `mddata.py`；完整 message 用 `mddata.py --full`）。
- **中间件**：ZMQ/AMQP 线上仍承载与 core 一致的 protobuf 字节（见 [ZMQ.md](ZMQ.md)、[AMQP.md](AMQP.md)）。

---

## 修改 proto 的约定

1. **勿随意改字段号**；新增字段用 optional / 新 message。
2. C++ 生成与 Python `_pb2` 需同步重编（CMake 构建 `ploutus` 目标）。
3. 对外命名遵循 [NAMING.md](NAMING.md)（如 `place_order_t`、`order_result_t`）。
4. 适配器层只做 **柜台 API ↔ 已有 protobuf** 映射，不引入第二套线协议。

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **通信模型（导读）** | [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md) |
| **全链路业务** | [E2E_PIPELINE.md](E2E_PIPELINE.md) |
| **四类 JSON 配置** | [CONFIG.md](CONFIG.md) |
| **模块缩写** | [MODULES.md](MODULES.md) |
| **Trade Server 消息** | [TRADE_SERVER.md](TRADE_SERVER.md) |
| **Python 直连下单** | 本文 § `PricerX.place_order`；示例 `test_ctp.py` |
| **中间件** | [ZMQ.md](ZMQ.md)、[AMQP.md](AMQP.md) |
| **文档总索引** | [docs/README.md](README.md) |
