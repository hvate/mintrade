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
| `BAT_PLC_ORD` | `batch_place_order_t` | 批量下单（`msg_t.h`：仅 WIND；本仓库 FTDC/CTP 默认不插入） |
| `ABT_ORD` | `cancel_order_t` | 按 `local_id` 撤单 |
| `EXT_ABT` | `cancel_order_t` | 按 `exchange_id` 撤单 |
| `ORD_STS` | `order_result_t` | 委托/成交回报 |
| `QUE_ORD` | `query_order_t` | 查询请求 |
| `DEPTH_STS` | `query_depth_result` | 深度查询结果 |
| `INSTR_STS` | `query_instrument_result` | 合约信息 |
| `COMIS_STS` | `query_commission_result` | 手续费 |
| `POS_STS` | `query_position_t` | 持仓 |
| `PLCORD_STS` | `query_placeorder_t` | 在途单 |
| `CUSCAP_STS` | `query_customercapital_t` | 资金 |
| `MONEY_TRANS_ORD` | — | 证券资金划转（股票） |

Proto：[`order_t.proto`](../src/core/protobuf/order_t.proto)、[`query_t.proto`](../src/core/protobuf/query_t.proto)。

> **QUERY 并非所有 TD 通用**。各柜台 `query_order_t.kind` 支持矩阵见 [VENDOR_SDK.md § 查询](VENDOR_SDK.md#查询query_t与持仓--资金)。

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
- **Protobuf**：调试、落盘解析时使用 `from ploutus.protobuf.market_data_t_pb2 import market_data_t` 等（见 `mddata.py`、`binary2mddata.py`）。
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
| **中间件** | [ZMQ.md](ZMQ.md)、[AMQP.md](AMQP.md) |
| **文档总索引** | [docs/README.md](README.md) |
