# 模块术语表（MODULES）

> **本文件是目录名 ↔ 中文名、Md/Td/Ss/Ts 等模块术语的权威说明。** 文档总索引见 [docs/README.md](README.md)；分阶段路径见 [LEARNING.md](LEARNING.md)。

本文件统一 **目录名 / 代码缩写** 与 **推荐中文名**，便于阅读 README、示例与学习指南。**不** 表示必须重命名源码目录或 CMake 目标；破坏性改名见文末「不宜擅自修改」。

---

## 1. 仓库与构建产物

| 名称 | 推荐中文名 | 职责 | 典型入口 |
|------|------------|------|----------|
| **mintrade** | 本 Git 仓库 | 工程根目录、`CMakeLists.txt` | 克隆路径 |
| **ploutus** | 运行时 / 工程名 | CMake `project`、Python 包名、`build/ploutus/` | `bash scripts/run-ploutus.sh` |
| **ploutus_core** / **ploutus_live** / **ploutus_backtest** | C++ 核心 / 实盘 / 回测静态库 | `src/core/` 编译为 `libploutus_core.a`、`libploutus_live.a`、`libploutus_backtest.a`，另合成汇总的 `libploutus.a` | `src/core/CMakeLists.txt` |
| **c_mod** / **libc_mod.so** | Python 原生扩展 | `ctypes` 绑定 C++ 对象 | `from ploutus import c_mod` |
| **libs/** | 静态库输出目录 | 各 `.a` 与适配器库 | 构建后 `libs/libploutus_core.a` 等 |
| **build/ploutus/** | 运行时包 | `libc_mod.so`、复制的 `mkt.py`/`prc.py`、厂商 `.so` | `PLOUTUS_HOME` |

---

## 2. C++ 核心（`src/core/`）

| 目录名 | 推荐中文名 | 职责 | Python / C++ 入口 |
|--------|------------|------|-------------------|
| `exchange/` | 交易所接入层 | 实盘侧 Md/Td：订阅登记、行情主备、FTDC 模板 | `mkt.Md`, `mkt.Td`；详见 [exchange/README.md](../src/core/exchange/README.md) |
| `backtest/` | 回测与仿真 | `exchange/`：录播 Md、仿真 Td、`td_rander_t`；`bridge/`：回测引擎 | `MdReplayer`、`simulator.TdMarket`、`backtest.py`；详见 [backtest/README.md](../src/core/backtest/README.md) |
| `signal/` | 信号服务 | 行情→因子 | `mkt.Ss`, `signal_server_t`；详见 [signal/README.md](../src/core/signal/README.md)、[algorithm/README.md](../src/core/signal/algorithm/README.md) |
| `trade/` | 交易服务 | 每账户一个交易核心：下单/撤单/查询、风控、账本（持仓 / 保证金）、对账、恢复 | `mkt.Ts`, `trade_server_t`；详见 [TRADE_SERVER.md](TRADE_SERVER.md)、[ARCHITECTURE.md](ARCHITECTURE.md) |
| `runtime/` | 运行时层 | 单线程执行器、组件统一关停 | `actor_t`、`engine_t` / `mkt.Engine`；详见 [runtime/README.md](../src/core/runtime/README.md) |
| `monitor/` | 监控与告警 | 柜台 / Ts / 行情 / 策略的告警汇总、限流、出口（日志、JSONL） | `alert_center_t`、`raise_alert`；详见 [monitor/README.md](../src/core/monitor/README.md) |
| `pricer/` | 策略与 Research 层 | regression、Pricer 回调、dump、条件单 | `prc.py`（`Strategy`, `PricerX`, `TickDumper`…）；执行层详见 [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) |
| `fix/` | FIX 消息类型（WIP） | `new_order_single_t`、`execution_report_t` 等头文件；供 `broker_t`（未编入默认构建） | —（内部 `#include "fix/..."`） |
| `db/` | 存储抽象 | journal、文件库 | `db.FileSysDb`, `src/core/db/filesys/` |
| `protobuf/` | 消息与协议 | `msg_t`、业务 payload | `ploutus.protobuf.*_pb2` |
| `interface/` | 收发抽象 | send + receptor 回调、关停接口 | `sender_i.h`, `receptor_i.h`, `lifecycle_i.h`；详见 [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md) |
| `conf/` | 配置 | 变量与 conf 文件 | `conf.py` |
| `json/` | JSON 读写 | simdjson 封装：读 conf、取值、合并、输出 | `<ploutus/json/json.h>` |
| `log/` | 日志 | C++/Python 日志级别 | `log.py` |
| `time/` | 交易日历与时间 | 时段、时钟 | `<ploutus/time/...>` |
| `utils/` | 解析与工具 | 策略/信号/风控解析 | `strategy_parser_t` 等 |
| `os/`, `example/` | 内部 / 示例 | 非对外稳定 API | — |

> **说明：`pricer/`** 历史命名偏窄，实际包含 **策略实现、回调 Pricer、tick/信号/模型落盘、条件单** 等，文档中称 **「策略与 Research 层」**，目录名保持不变。

---

## 3. Python 包（`src/python/scripts/` → `build/ploutus/`）

| 模块文件 | 推荐中文名 | 职责 | 主要符号 |
|----------|------------|------|----------|
| **c_mod** | 原生绑定层 | 加载 `libc_mod.so` | `c_mod` CDLL |
| **mkt** | 行情与交易接入 | Md/Td/Ss/Ts、中间件 Md、回放 | `Md`, `Td`, `Ss`, `Ts`, `AmqMd`, `ZmqMd`, `MdReplayer` |
| **prc** | 策略与 Research（Python 面） | 策略启动、Pricer 子类、dumpers | `Strategy`, `PricerX`, `TickDumper`, `QueryDumper` |
| **db** | 文件落盘 | 文件系统 DB | `FileSysDb` |
| **log** | 日志 | 级别与输出 | `log.info` 等 |
| **conf** | 配置工具 | conf 读写 | `conf.add`, `conf.dump` |
| **backtest** | 回测 | bridge / 数据分析 | `DataAnalyzer` 等 |
| **simulator** | 仿真行情/交易 | 无柜台联调 | `SimMd`, `SimTd` |
| **strategy/** | 纯 Python 策略子包 | 与 C++ regression 并行 | `intraday_breakout` 等 |
| **symbol_info_process** | 合约信息运维 | 批量合约元数据 | 独立脚本，慎 `import *` |

> **说明：`mkt`** = **market** 的缩写，指 **行情与交易服务组装**（含 Ss/Ts），不是单独的「只有行情」模块。

---

## 4. 服务缩写对照

| 缩写 | 英文全称 | 推荐中文名 | C++ | Python |
|------|----------|------------|-----|--------|
| **Md** | Market Data | 行情 | `md_exchange_t` | `mkt.Md` |
| **Td** | Trader | 交易/下单 | `td_exchange_t` | `mkt.Td` |
| **Ss** | Signal Server | 信号服务 | `signal_server_t` | `mkt.Ss` |
| **Ts** | Trade Server | 交易服务 | `trade_server_t` | `mkt.Ts` |

典型组装（实盘或回放）：`Md` + `Td` → `Ss(md)` + `Ts(td)` → `prc.Strategy(...)`。行情可 **直连柜台** `mkt.Md(type=…)`，或经 **ZMQ / AMQP 中继** `ZmqMd` / `AmqMd`（见根 [README §数据流（实盘）](../README.md#数据流实盘)）。示例见 [`trade_server.py`](../src/examples/python/live/trade_server.py)。

---

## 5. 柜台适配器（`src/adapters/`）

| 目录名 | 说明 | 文档处理 |
|--------|------|----------|
| `ctp` | 期货 CTP（行业 Md/Td API） | **保持**；示例最多 |
| `xtp`, `rem`, `ustp` | 各券商/厂商 API | **保持** |
| `sipui`, `gxmd`, `remd`, `dcel2`, `gxl2p`, `ustpl2` | 深度/L2/证券等 | **保持**；见 [ADAPTERS.md](ADAPTERS.md)、[VENDOR_SDK.md](VENDOR_SDK.md) |

适配器目录名与厂商 SDK 一致，**不做** 中文或泛化重命名。能力矩阵（Md/Td/L2/示例）见 [ADAPTERS.md](ADAPTERS.md)。

---

## 6. 中间件（`src/middleware/`）

| 目录名 | 推荐中文名 | 职责 | Python 示例 |
|--------|------------|------|---------------|
| `amqp/` | RabbitMQ 行情中继 | CTP 等 → AMQP → 客户端 `AmqMd` | `amqsvr.py`, `amqmd.py` |
| `zmq/` | ZeroMQ 行情中继 | PUB/SUB 行情分发 | `zmqsvr.py`, `zmqmd.py` |

构建开关：`PLOUTUS_BUILD_AMQP`、`PLOUTUS_BUILD_ZMQ`。步骤见 [AMQP.md](AMQP.md)、[ZMQ.md](ZMQ.md)。

---

## 7. 示例与测试

| 路径 | 推荐中文名 | 说明 |
|------|------------|------|
| `src/examples/python/` | Python 联调示例 | 非单元测试；见 [examples/README.md](../src/examples/README.md) |
| `tests/` | C++ 单元测试 | Catch2 目标 `ut`，`ctest -R ploutus_ut`；按模块分子目录（`time/`、`core/`、`conf/`、`runtime/`、`trade/`、`md/`、`signal/`、`strategy/`、`backtest/`、`utils/`、`middleware/`、`adapters/`、`fix/`），**单测说明**见 [tests/README.md](../tests/README.md) |
| `thirdparty/` | 框架级 vendored 库 | zeromq、rabbitmq-c、protobuf、spdlog、simdjson：`fetch-vendor.sh` 拉取固定版本；`spsc/spsc_new.h`（自研 SPSC 无锁队列，FTDC 行情分发用）与 `boost-endian` 直接放在仓库里，原样不格式化 |

---

## 8. 改名建议分级

| 级别 | 做法 | 示例 |
|------|------|------|
| **保持** | 行业/厂商/已发布 API | `ctp`, `Md`/`Td`, `ploutus`, `libc_mod.so` |
| **仅文档别名** | README / 本表中文名 | `pricer` → 策略与 Research 层；`mkt` → 行情与交易接入 |
| **安全文案** | 注释、标题、学习路径 | 本文件、`src/core/README.md` |
| **破坏性（勿擅自）** | 改目录、改 CMake target、改 `.so` 名 | `src/core/pricer/` → `strategy/`；`ploutus_core` → `mintrade_core` |

---

## 9. 相关文档

- [docs/README.md](README.md) — `docs/` 分类索引与推荐阅读顺序
- [E2E_PIPELINE.md](E2E_PIPELINE.md) — 七阶段全链路业务
- [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) — 因子 → 下单决策
- [SIGNAL_LEARNING.md](SIGNAL_LEARNING.md) — 因子学习问答（可选）
- [ADAPTERS.md](ADAPTERS.md) — 13 适配器能力矩阵、Python `type` 0 起编号
- [VENDOR_SDK.md](VENDOR_SDK.md) — 厂商 SDK 放置
- [ADAPTERS_UPGRADE.md](ADAPTERS_UPGRADE.md) — 适配器 SDK 升级
- [CONTRIBUTING.md](CONTRIBUTING.md) — 构建与贡献约定
- [PYTHON_MIGRATION.md](PYTHON_MIGRATION.md) — Python 3 迁移规划
- [src/core/README.md](../src/core/README.md) — 核心子目录中文对照（含 `fix/`、未编入构建的 `.cpp`）
- [exchange/README.md](../src/core/exchange/README.md) — Exchange 层：录播、仿真 Td、FTDC 模板
- [signal/README.md](../src/core/signal/README.md) — Signal Server 架构与 `SUB_SIG`
- [algorithm/README.md](../src/core/signal/algorithm/README.md) — 12 种因子 `var` 算法详解
- [LEARNING.md](LEARNING.md) — 分阶段学习（Phase 1 起可对照本表）
- [CONFIG.md](CONFIG.md) — 四类 JSON 配置（signals / symbol / strategy / risk）
- [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md) — sender/receptor 通信模型与本地订阅
- [PROTOBUF.md](PROTOBUF.md) — `msg_t` 与 Protobuf 线协议
- [TROUBLESHOOTING.md](TROUBLESHOOTING.md) — 构建/运行排错
- [TRADE_SERVER.md](TRADE_SERVER.md) — Trade Server（Ts）
- [CI_REPLAY.md](CI_REPLAY.md) — 录播回放冒烟与 CI
- [scripts/README.md](../scripts/README.md) — `scripts/` 脚本索引
- [BACKTEST.md](BACKTEST.md) — 带因子的完整回测（路径 A/B、配置与示例脚本）
- [NAMING.md](NAMING.md) — 代码命名规范（`*_t`、`*_i`）
- [examples/README.md](../src/examples/README.md) — 示例与模块覆盖矩阵
