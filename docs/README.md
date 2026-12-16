# 文档索引

> **本目录（`docs/`）的中文导航入口。** 根目录 [README.md](../README.md) 保留项目概览与快速开始；各专篇文首标注**权威范围**，细节以专篇为准，避免在多处重复长表。

### 文件命名约定

| 规则 | 示例 |
|------|------|
| 全大写 + 下划线，与主题一一对应 | `CONFIG.md`、`TRADE_SERVER.md` |
| 信号/策略相关以 `SIGNAL_` 前缀成组 | `SIGNAL_LEARNING.md`、`SIGNAL_TO_ORDER.md` |
| 适配器文档以 `ADAPTERS` 为前缀 | `ADAPTERS.md`、`ADAPTERS_UPGRADE.md` |
| 中间件按**协议/实现名**（与 `src/middleware/` 对齐） | `ZMQ.md`、`AMQP.md` |
| 全链路用简短缩写 | `E2E_PIPELINE.md` |
| CI/运维专题独立短名 | `CI_REPLAY.md`（录播冒烟） |

**Md/Td 工厂 type**：Python `mkt.Md` / `mkt.Td` 的 `type` 取值见 [ADAPTERS.md § Python 工厂 type 速查](ADAPTERS.md#python-工厂-type-速查)。

## 推荐阅读路径（浓缩）

| 阶段 | 顺序 | 文档 |
|------|------|------|
| **入门** | 1 → 2 → 3 | [MODULES](MODULES.md) → [ARCHITECTURE](ARCHITECTURE.md)（分层与线程）→ [src/core/README](../src/core/README.md) → [LEARNING](LEARNING.md) |
| **通信与全链路** | 4 → 5 → 6 | [SENDER_RECEPTOR](SENDER_RECEPTOR.md) → [E2E_PIPELINE](E2E_PIPELINE.md) → [PROTOBUF](PROTOBUF.md)（查字段时） |
| **因子与策略** | 7 → 8 → 9 → 10 | [signal/README](../src/core/signal/README.md) → [algorithm/README](../src/core/signal/algorithm/README.md) → [SIGNAL_LEARNING](SIGNAL_LEARNING.md)（可选）→ [SIGNAL_TO_ORDER](SIGNAL_TO_ORDER.md) |
| **配置与交易服务** | 11 → 12 | [CONFIG](CONFIG.md) → [TRADE_SERVER](TRADE_SERVER.md) |
| **动手与回测** | 13 → 14 → 15 | [examples/README](../src/examples/README.md) → [BACKTEST](BACKTEST.md) → [CI_REPLAY](CI_REPLAY.md) |
| **贡献与排错** | 16 → 17 | [CONTRIBUTING](CONTRIBUTING.md) + [CATCH2](CATCH2.md) / [tests/README](../tests/README.md) → [TROUBLESHOOTING](TROUBLESHOOTING.md) |

完整分阶段任务（Phase 0–8、每日节奏）见 [LEARNING.md](LEARNING.md)。

---

## 入门 / 架构

| 序 | 文档 | 说明 |
|----|------|------|
| 1 | [MODULES.md](MODULES.md) | **模块术语表**：目录名 ↔ 中文名、Md/Td/Ss/Ts、Python 包；新人首读 |
| — | [ARCHITECTURE.md](ARCHITECTURE.md) | **运行时架构**：行情 → 因子 → 策略事件线程 → 交易命令队列 → 每账户一个交易核心；线程、队列、顺序保证、对账与告警 |
| 2 | [LEARNING.md](LEARNING.md) | **从零学习路径**（Phase 0–8）：构建 → 目录 → 全链路 → 示例 → 回测 → 单测 |
| — | [src/core/README.md](../src/core/README.md) | `src/core/` 子模块总览（exchange / signal / trade / pricer / bridge） |
| — | [src/core/exchange/README.md](../src/core/exchange/README.md) | **Exchange 层**：录播、仿真 Td、FTDC 模板 vs 适配器 |
| — | [include/ploutus/README.md](../include/ploutus/README.md) | 对外 C++ 头文件 `#include <ploutus/...>` 约定 |

---

## 全链路 / 消息模型

| 序 | 文档 | 说明 |
|----|------|------|
| 4 | [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md) | **通信模型权威**：`msg_t`、`sender_i`/`receptor_i`、本地/远程订阅 |
| — | [src/core/exchange/README.md](../src/core/exchange/README.md) | Md/Td 接入、`MdReplayer`、`td_sim_i` 与 FTDC 模板 |
| 5 | [E2E_PIPELINE.md](E2E_PIPELINE.md) | **全链路业务权威**：行情 → K 线 → 因子 → 策略 → 下单 → 订单/仓位（七阶段） |
| 6 | [PROTOBUF.md](PROTOBUF.md) | **`msg_t` 与 Protobuf**：Md/Td/Ss 类型码；Python `PricerX.place_order` 与 `order_result_t` 单号 |

---

## 信号与因子

| 序 | 文档 | 说明 |
|----|------|------|
| 7 | [src/core/signal/README.md](../src/core/signal/README.md) | **Signal Server 架构**：`signals.conf`、`SUB_SIG`、七步示例 |
| 8 | [src/core/signal/algorithm/README.md](../src/core/signal/algorithm/README.md) | **12 种 `var` 算法**：公式与配置字段（权威） |
| 9 | [SIGNAL_LEARNING.md](SIGNAL_LEARNING.md) | **因子学习问答**：tv 逐步演算、零基础路线 |

---

## 策略与下单

| 序 | 文档 | 说明 |
|----|------|------|
| 10 | [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) | **因子 → 下单**：`exec_mode` 定价、手数、`PLC_ORD` 链；`regression.smoke` 数字例 |
| — | [PRICER_TYPE.md](PRICER_TYPE.md) | **全部 13 种 `pricer_type`**：路由、触发时机、决策逻辑与配置 |
| — | [src/core/pricer/strategy/README.md](../src/core/pricer/strategy/README.md) | **`regression_t`**：`pricer_type`、`order_handler_t`、C++ demo 索引 |
| — | [src/core/pricer/README.md](../src/core/pricer/README.md) | Pricer 层：TickDumper、CondTrader 等工具类 |
| 11 | [CONFIG.md](CONFIG.md) | **四类 JSON 配置**：`signals` / `symbol` / `strategy` / `risk` 字段与交叉引用 |
| 12 | [TRADE_SERVER.md](TRADE_SERVER.md) | **Trade Server**：下单/撤单、local_id 映射、风控、`init_query` |
| — | [src/core/monitor/README.md](../src/core/monitor/README.md) | **监控与告警**：`alert_center_t`、限流、JSONL 出口、全部告警码 |

---

## 回测

| 序 | 文档 | 说明 |
|----|------|------|
| 13 | [BACKTEST.md](BACKTEST.md) | **带因子回测权威**：路径 A（单次回放）/ 路径 B（bridge）、C++ demo 对照 |
| — | [src/core/backtest/bridge/README.md](../src/core/backtest/bridge/README.md) | Bridge C++ 内部：`regression_fast_t`、`td_sim_i`、PnL 统计 |
| 14 | [CI_REPLAY.md](CI_REPLAY.md) | **录播冒烟**：生成小样、`MdReplayer`、与 GitHub Actions CI 对齐 |

---

## 适配器 / SDK

| 序 | 文档 | 说明 |
|----|------|------|
| 15 | [ADAPTERS.md](ADAPTERS.md) | **能力矩阵权威**：**13** 个适配器目录、Md/Td/L2/query、Python `mkt.Md`/`mkt.Td` **0 起 type**（Md 0–13、Td 0–4） |
| 16 | [VENDOR_SDK.md](VENDOR_SDK.md) | **厂商 SDK 放置**：版本目录、必需 `.so`、CMake 跳过与运行时拷贝 |
| 17 | [ADAPTERS_UPGRADE.md](ADAPTERS_UPGRADE.md) | **已有适配器 SDK 升级**：bump `*VER`、重编、验证清单 |
| 17a | [MD_FAILOVER.md](MD_FAILOVER.md) | **多路行情主备**：`md_merger_t` 同一合约接多路行情，先到先用、去重保序、断流告警 |

---

## 中间件（ZMQ / AMQP）

| 序 | 文档 | 说明 |
|----|------|------|
| 18 | [ZMQ.md](ZMQ.md) | ZeroMQ 双通道、`md_exchange_t` 客户端、构建与运行手册 |
| 19 | [AMQP.md](AMQP.md) | RabbitMQ 安装、`amqsvr.py` / `amqmd.py`、rabbitmq-c 构建选项 |

---

## 构建 / 贡献 / CI

| 序 | 文档 | 说明 |
|----|------|------|
| 20 | [CONTRIBUTING.md](CONTRIBUTING.md) | 构建预设、C++17 上限、新增/升级适配器、单测入口 |
| 21 | [NAMING.md](NAMING.md) | C++ 命名：`*_t`、`*_i`、snake_case、公共头包含约定 |
| — | [CPP_STYLE.md](CPP_STYLE.md) | **C++ 排版与注释**：版权头、namespace、继承冒号；vendor SDK 排除范围 |
| — | [CATCH2.md](CATCH2.md) | **Catch2 入门教程**：v1.12.2 语法、fixture、学习路径（运维见 tests/README） |
| — | [scripts/README.md](../scripts/README.md) | `build-*.sh`、`run-ploutus.sh`、环境变量（构建权威） |
| — | [tests/README.md](../tests/README.md) | 单测：`build-ut`、`ploutus_ut`、Catch2 标签 |
| — | [src/examples/README.md](../src/examples/README.md) | Python 联调脚本索引（39 个） |
| — | [src/examples/cpp/README.md](../src/examples/cpp/README.md) | C++ `demo_*` 索引（**37** 个可执行；`run-cpp-demos.sh` core 组 **25** 个离线 demo） |

---

## 排错 / 迁移

| 序 | 文档 | 说明 |
|----|------|------|
| 22 | [TROUBLESHOOTING.md](TROUBLESHOOTING.md) | **排错权威**：构建 skip、第三方依赖、CTP 链接、CXXABI、libpcap、拒单、PnL=0 |
| 23 | [PYTHON_MIGRATION.md](PYTHON_MIGRATION.md) | Python 2.7 现状与 Py3 / pybind11 迁移规划（无实现步骤） |

---

## 仓库外 README（与 `docs/` 配套）

| 路径 | 说明 |
|------|------|
| [README.md](../README.md) | 项目总览、架构图、快速开始、CMake 选项表 |
| [TODO.md](../TODO.md) | 工程待办与文档入口备注 |
| [packaging/README.md](../packaging/README.md) | RPM 打包（`PLOUTUS_BUILD_RPM`） |
| [libs/README.md](../libs/README.md) | 静态库输出说明 |

---

## 按角色速查

| 你想… | 从这里开始 |
|--------|------------|
| 第一次克隆仓库 | [LEARNING.md](LEARNING.md) Phase 0 + [scripts/README.md](../scripts/README.md) |
| 理解一条 tick 如何变成持仓 | [E2E_PIPELINE.md](E2E_PIPELINE.md) |
| 搞懂 `msg_t` 怎么传递 | [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md) |
| 配因子、跑 smoke | [CONFIG.md](CONFIG.md) + [signal/README](../src/core/signal/README.md) |
| 跑带因子回测 | [BACKTEST.md](BACKTEST.md) |
| 接新柜台 / 升级 SDK | [VENDOR_SDK.md](VENDOR_SDK.md) → [ADAPTERS.md](ADAPTERS.md) |
| CI 挂了 / 本地跑不起来 | [TROUBLESHOOTING.md](TROUBLESHOOTING.md) |
