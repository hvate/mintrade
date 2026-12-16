# mintrade / ploutus 学习指南

面向第一次接触本仓库的开发者，按「能跑起来 → 看懂结构 → 跟一条业务链」的顺序阅读即可。

**新人文档顺序**（完整分类表见 [docs/README.md](README.md)）：[MODULES.md](MODULES.md) → [src/core/README.md](../src/core/README.md) → [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md) → **[E2E_PIPELINE.md](E2E_PIPELINE.md)** → [signal/README.md](../src/core/signal/README.md) → [algorithm/README.md](../src/core/signal/algorithm/README.md) → [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) → [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) → [CONFIG.md](CONFIG.md) → 本文 → [src/examples/README.md](../src/examples/README.md) → [BACKTEST.md](BACKTEST.md)（协议细节见 [PROTOBUF.md](PROTOBUF.md)）。

---

## 1. 项目是什么

**mintrade** 是本 Git 仓库名；**ploutus** 是 CMake 工程名、Python 包名和运行时目录名。这是一套面向国内期货、证券等市场的 **C++ 量化交易框架**：底层用 C++17 对接多家柜台（CTP、XTP、REM、USTP 等），上层策略与运维脚本主要用 **Python 2.7 + ctypes** 调用 `libc_mod.so`。核心能力包括：实盘/仿真行情与下单、Signal Server 因子计算、Trade Server 订单与风控、文件 journal 落盘、历史回放、bridge 回测，以及可选 ZeroMQ / RabbitMQ 行情分发。数据与控制在同一套 **Protobuf 消息 + sender/receptor** 抽象上流转，便于换柜台或插中间层。

---

## 2. 前置知识

| 领域 | 建议掌握程度 |
|------|----------------|
| **C++17（上限）** | 类、智能指针、虚接口；能读 `src/core/` 与 `src/adapters/`。**不得使用 C++20**（如 `std::format`、`std::source_location`）；CMake 全局 `CMAKE_CXX_STANDARD=17` |
| **CMake** | 选项、`add_subdirectory`、静态库/动态库输出路径 |
| **Python 2.7 + ctypes** | `CDLL`、`_as_parameter_`、与 C 结构体/函数对接 |
| **Protobuf** | 消息类型、`msg_t` 类型码与业务 payload 的关系 → [PROTOBUF.md](PROTOBUF.md) |
| **期货 / CTP 基础** | 行情订阅、报单/撤单、经纪商 front 地址、模拟/实盘账号概念 |
| **Linux (CentOS 7)** | `yum`、`scl enable devtoolset-10`、`LD_LIBRARY_PATH` |

官方构建环境为 **CentOS 7 / RHEL7**，不支持 Windows/旧 GNU Make 流程。

---

## 3. 推荐学习顺序

### Phase 0：环境搭建与首次构建

**目标**：在本机得到 `build/ploutus/libc_mod.so` 并能加载。

1. 通读根目录 [README.md](../README.md) 的「环境要求」「依赖说明」「CentOS 7 快速开始」。
2. 首次安装（需 root）：
   ```bash
   sudo bash scripts/bootstrap-centos7.sh
   ```
3. 进入 devtoolset-10 并编译：
   ```bash
   scl enable devtoolset-10 bash
   cd /path/to/mintrade   # 仓库根目录
   bash scripts/build-centos7.sh
   ```
   仅要 CTP + 核心时可改用 `scripts/build-minimal.sh`（见 [CONTRIBUTING.md](CONTRIBUTING.md)）。
4. 安装 Python 包（可选，与下面二选一）：
   ```bash
   cd build && python2 setup.py install --force
   ```
5. **运行示例一律优先用**：
   ```bash
   bash scripts/run-ploutus.sh python2 -c "from ploutus import c_mod; print('ok')"
   ```
   该脚本会设置 `PLOUTUS_HOME`、`LD_LIBRARY_PATH` 和 devtoolset 的 `libstdc++`。

**验收**：`build/ploutus/` 下有 `libc_mod.so`、`mkt.py`、`prc.py` 等；上述 import 不报错。

---

### Phase 1：目录地图与命名

**目标**：知道源码、构建产物、公共头各在哪。

1. 先读 **[MODULES.md](MODULES.md)**：目录名 ↔ 推荐中文名（如 `pricer/` = 策略与 Research 层，`mkt` = 行情与交易接入，`Ss`/`Ts` = 信号/交易服务）。
2. 对照 README「目录结构」表，在磁盘上走一遍：
   - `src/core/` — 业务核心（子目录说明见 [src/core/README.md](../src/core/README.md)；策略执行见 [pricer/strategy/README.md](../src/core/pricer/strategy/README.md)）
   - `src/adapters/` — 各柜台
   - `src/middleware/` — RabbitMQ (amqp) / ZeroMQ (zmq) 行情中继
   - `src/python/scripts/` — Python 源码（构建后复制到 `build/ploutus/`）
   - `src/examples/python/` — Python 示例脚本；`src/examples/cpp/` — C++ 回测 demo（**37** 个可执行 `demo_*`）
   - `tests/` — Catch2 单测（`time/`、`core/`、`trade/`、`md/`、`signal/`、`strategy/`、`bridge/`、`utils/`、`middleware/`；见 [tests/README.md](../tests/README.md)）
   - `libs/` — 静态库 `.a`
   - `build/ploutus/` — **运行时包**（勿与源码混淆）
   - `include/ploutus/` — 对外 C++ 头（symlink 到 `src/core/`）
3. 阅读 [NAMING.md](NAMING.md)：`*_t` 类型、`*_i` 接口、`snake_case` 方法、成员尾 `_`、对外 `#include <ploutus/...>`。
4. 若需放柜台 SDK：[VENDOR_SDK.md](VENDOR_SDK.md)（路径、`PLOUTUS_BUILD_*`、缺失时 CMake 跳过、**query_t 查询差异** §「查询」）。
5. 柜台能力对照：[ADAPTERS.md](ADAPTERS.md)（Md/Td/L2/query、Python `type` 常量、EL7 默认 build）；构建/运行脚本索引：[scripts/README.md](../scripts/README.md)。

**验收**：能解释「改 C++ 核心」vs「改适配器」vs「改 Python 脚本」分别改哪个目录；能说出 `Md`/`Td`/`Ss`/`Ts` 各指什么。

---

### Phase 2：核心概念（消息、服务、适配器）

**目标**：理解一条 tick 从柜台到策略的大致路径。

**全链路一篇通读**（推荐 Phase 2 首读）：**[E2E_PIPELINE.md](E2E_PIPELINE.md)**（阶段 1–7、时序图、回放 vs 实盘、demo 命令）。通信抽象读 [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md)；类型码读 [PROTOBUF.md](PROTOBUF.md)。

建议阅读顺序（细节以各专篇为准，本文不重复长表）：

1. [E2E_PIPELINE.md](E2E_PIPELINE.md) + [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md)
2. [signal/README.md](../src/core/signal/README.md) + [algorithm/README.md](../src/core/signal/algorithm/README.md)（动手见 signal README §16）
3. [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) + [pricer/strategy/README.md](../src/core/pricer/strategy/README.md)
4. [TRADE_SERVER.md](TRADE_SERVER.md) + [ADAPTERS.md](ADAPTERS.md)（CTP 样板 `src/adapters/ctp/`）

**验收**：能口述：`Md`/`Td` → Signal Server / Trade Server → `Strategy` 各一层做什么。

---

### Phase 3：跑通一个 example（推荐路径）

**目标**：不连实盘也能跑通「回放 → 落盘」或「回放 → 策略骨架」。

1. 读 [`src/examples/README.md`](../src/examples/README.md) 的环境变量：`PLOUTUS_HOME`、`PLOUTUS_REPLAY_DIR`、`PLOUTUS_REPLAY_FILE`、`PLOUTUS_CONFIG_DIR`；四类 conf 字段见 [CONFIG.md](CONFIG.md)。
2. 录播数据：`replayed_futures/` 含 **`20161111.new` 等小样**（见 [CI_REPLAY.md](CI_REPLAY.md)）；缺失时用 [`generate_replay_sample.py`](../src/examples/python/backtest/generate_replay_sample.py) 生成，或设 `PLOUTUS_REPLAY_*` 指向自备 tick 文件。
3. **一律用 `run-ploutus.sh` 启动**（`LD_LIBRARY_PATH` + devtoolset `libstdc++`）：
   ```bash
   cd /path/to/mintrade
   bash scripts/run-ploutus.sh python2 src/examples/python/backtest/replay.py
   ```
   对应脚本：[`replay.py`](../src/examples/python/backtest/replay.py)（`MdReplayer` + `TickDumper` + `FileSysDb`）。
4. **策略骨架（模拟 TD）**：
   ```bash
   bash scripts/run-ploutus.sh python2 src/examples/python/live/trade_server.py
   ```
   [`trade_server.py`](../src/examples/python/live/trade_server.py)：`TdRander` + `MdReplayer` + Trade Server / Signal Server + `prc.Strategy(...)`，然后 `strat.start()` + `md.run()`。示例 conf 见 [CONFIG.md](CONFIG.md)（`signals.conf`、`symbol_list.conf`、`strategy.conf`、`risk.conf`）。
5. **稍深**：[`test_pricerx.py`](../src/examples/python/backtest/test_pricerx.py)（`PricerX` 订阅/下单）。
6. 所有示例在 import `ploutus` 前调用 [`ploutus_env.setup()`](../src/examples/python/ploutus_env.py)。Python 侧 API 已统一 **`snake_case`**（如 [`query_contract.py`](../src/examples/python/live/query_contract.py) 中的 `QueryDumper` 方法），勿沿用旧 camelCase 名。
7. **中间件（可选）**：[`amqsvr.py`](../src/examples/python/live/amqsvr.py) / [`amqmd.py`](../src/examples/python/live/amqmd.py)（CTP → RabbitMQ，见 [AMQP.md](AMQP.md)）；[`zmqsvr.py`](../src/examples/python/live/zmqsvr.py) / [`zmqmd.py`](../src/examples/python/live/zmqmd.py)（CTP → ZMQ）。需全量或 `build-minimal.sh` 构建；纯回放/回测可用 [`build-replay.sh`](../scripts/build-replay.sh) 跳过中间件。
8. **带因子回测（可选）**：[`run_factor_replay.py`](../src/examples/python/backtest/run_factor_replay.py)（路径 A）；或 [`dump_market_update.py`](../src/examples/python/backtest/dump_market_update.py) → [`run_factor_backtest.py`](../src/examples/python/backtest/run_factor_backtest.py)（路径 B，见 [BACKTEST.md](BACKTEST.md)）。
9. **Signal Server 专项（可选，由浅入深）** — 与 Phase 2 §4 呼应，见 [signal/README.md](../src/core/signal/README.md) §16；算法细节见 [algorithm/README.md](../src/core/signal/algorithm/README.md)：

   | 步骤 | 命令 | 说明 |
   |------|------|------|
   | 1 | `list_signals_conf.py` 或 `./build/ploutus/demo_list_signals_conf` | 校验 `signals.conf` / `symbol_list.conf`，不启动 Signal Server |
   | 2 | `bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py` | 若无 `rb20161111.new`，生成 rb1705 小样 tick |
   | 3 | `./build/ploutus/demo_signal_single_factor` | C++：单因子远程 `SUB_SIG`，最小 stdout |
   | 4 | `./build/ploutus/demo_signal_factor_print` | C++：独立 Signal Server，远程 `SUB_SIG`，stdout 打印 `PUB_SIG` |
   | 5 | `./build/ploutus/demo_signal_local_sub` | C++：本地 `SUB_SIG` + pinger 空脉冲 |
   | 6 | `bash scripts/run-ploutus.sh python2 src/examples/python/backtest/dump_market_update.py` | Python：tick → `mkt.Ss` → `SignalDumper` → `*.market_update` |
   | 7 | `print_market_update_factors.py` 或 `./build/ploutus/demo_print_market_update_factors` | 只读查看录播文件中的因子字段 |

   完整 Trade Server + Strategy 链路见步骤 8 路径 A/B；C++ demo 索引见 [examples/cpp/README.md](../src/examples/cpp/README.md)。

**实盘柜台**（有账号/SDK 后再试）：`test_ctp.py`、`ustp.py`、`xtp.py` 等（仓库**无**独立 `ctp.py`）；勿把真实口令提交 Git。

**验收**：`replay.py` 能跑完；理解 `ploutus_env.setup()` 在 import `ploutus` 之前做了什么。

---

### Phase 4：策略层 (pricer) / regression

**目标**：理解团队主要的 C++ 策略实现与 Python 启动方式（`pricer/` 文档中称 **策略与 Research 层**，见 [MODULES.md](MODULES.md)）。

1. Python 入口模块：
   - [`mkt.py`](../src/python/scripts/mkt.py) — 行情与交易接入：`Md` / `Td` / `Ss` / `Ts`（Ts 行为见 [TRADE_SERVER.md](TRADE_SERVER.md)）
   - [`prc.py`](../src/python/scripts/prc.py) — 策略与 Research：`Strategy`、`PricerX`、各类 Dumper
2. **先读** [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)（因子→信号→下单价格/手数，白话 + smoke 数字例子），再读 [pricer/strategy/README.md](../src/core/pricer/strategy/README.md)（`pricer_type`、订单链、配置字段），再扫 C++ 源码：
   - [`regression_t.h`](../src/core/pricer/strategy/regression_t.h)
   - 同目录 `regression_t_*_logic.cpp` — 各类子策略逻辑
   - 辅助：`order_handler_t`、`position_monitor_t`、`signal_dumper_t` 等

   K 线与 Signal Server 因子**并行**消费 tick，无独立 K 线服务；`BAR_TOP` / `BAR_INTERVAL` / `VOLUME_BAR` 等见 [E2E_PIPELINE.md §阶段 2](E2E_PIPELINE.md#阶段-2k-线策略侧非-signal-server)、[pricer/strategy/README.md](../src/core/pricer/strategy/README.md) §4；动手：`demo_bar_factor`。

3. 配置解析：[CONFIG.md](CONFIG.md) 四类 JSON ↔ `*_parser_t.*`；**策略参数**见 [CONFIG.md § strategy_info.conf](CONFIG.md#strategy_infoconf)（完整字段 + `pricer_type` 速查）；示例 conf 在 [`config/`](../config/)（`signals.conf`、`strategy_info.conf`、`risk.conf` 等）。
4. Python 侧纯策略子包（较少绑 C++ regression）：`src/python/scripts/strategy/`（`factory.py`、`strategy.py` 等）。
5. **当前 Strategy API**（与 `trade_server.py` 一致）：
   ```python
   strat = prc.Strategy(strategy_name, tradingday, ts, ss)
   strat.start()
   md.run()
   ```
   四参顺序为 **策略名、交易日、Trade Server、Signal Server**；C++ 实现主体在 `pricer/strategy/regression_t.cpp`（回测包装是 `backtest/bridge/regression_host_t`，见 Phase 5）。

6. **C++ Strategy 专项 demo**（由浅入深，见 [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) §10）：

   | 步骤 | 命令 | 说明 |
   |------|------|------|
   | 1 | `./build/ploutus/demo_regression_construct` | 构造 smoke，无需 tick 文件 |
   | 2 | `PLOUTUS_REPLAY_MAX_TICKS=50 ./build/ploutus/demo_pricer_order_handler` | `order_handler_t` + 本地 SUB_SYM（需 `rb20161111.new`） |
   | 3 | `./build/ploutus/demo_strategy_dry_run` | 全链路 regression + dry-run Td |
   | 4 | `./build/ploutus/demo_historical_tick_replay` | 完整回放 + TdRander 仿真成交 |

**验收**：能写出正确的 `prc.Strategy(strategy_name, tradingday, ts, ss)`；知道 conf 与 C++ parser 的对应关系。

---

### Phase 5：bridge / 回测

**实操指南（带因子完整回测）**：见 **[BACKTEST.md](BACKTEST.md)**（路径 A 单次回放、路径 B `SignalDumper` + `RegressionFast`、配置与环境变量）。

**目标**：区分「文件回放 `MdReplayer`」与「**bridge** 在录播 + **仿真 TD** 上驱动 `regression_t` 并统计 PnL/成交」，能按阅读顺序跟完 C++ 与 Python 封装。

**前置**（Phase 1–4）：目录与 `Md`/`Td`/Signal Server/Trade Server 概念、`replay.py` 或 `trade_server.py` 跑通、`prc.Strategy(...)` 与 `signals.conf` 等 conf 位置、`pricer/strategy/regression_t` 至少扫过头文件。构建回测路径可用 `bash scripts/build-replay.sh`（核心 + CTP，无 ZMQ/AMQP）。

#### 两条路径对比

| 路径 | 典型入口 | 产出 |
|------|----------|------|
| **回放落盘** | `MdReplayer` + `TickDumper` | tick journal，不算策略 PnL |
| **bridge 回测** | `bridge_marketdata_t` / `RegressionFast` + `td_sim_i` | PnL、成交笔数、滑点等 |

#### 推荐阅读顺序（C++ → Python）

1. **[`bridge_t.h` / `bridge_t.cpp`](../src/core/backtest/bridge/bridge_t.h)** — 抽象：`add_strategy()`、`run()`、`get_total_pnl()` 等；持有 `td_sim_i` 与策略列表。
2. **[`bridge_marketdata_t`](../src/core/backtest/bridge/bridge_marketdata_t.h)** — 从录播文件向 bridge 注入行情；构造需 `inputfile`、`tradingday`、`td_sim`。
3. **[`backtest/bridge/regression_host_t`](../src/core/backtest/bridge/regression_host_t.h)** — 回测用 **薄包装**（内置 fake td/ss，`feed`/`get_pnl`）；以前也叫 `regression_t`，已改名，和下面 pricer 层的策略类区分开。
4. **[`regression_fast_t`](../src/core/backtest/bridge/regression_fast_t.h) / [`regressionv3_t`](../src/core/backtest/bridge/regression_v3_t.h)** — 更快或 v3 变体（源文件名为 `regression_v3_t.*`）；Python 对应 `backtest.RegressionFast` 等。
5. **[`pricer/strategy/regression_t`](../src/core/pricer/strategy/regression_t.h)** — **策略核心**（订单、持仓、信号订阅）；bridge 与实盘 Trade Server / Signal Server 最终都驱动这一层。
6. **[`backtest.py`](../src/python/scripts/backtest.py)** — `DataAnalyzer`（滑点/统计）、`Bridge` / `BridgeMarketdata`、`RegressionFast`、`Regression` 的 ctypes 封装；`from ploutus import backtest`。
7. **[`backtest/exchange/td_sim_i.h`](../src/core/backtest/exchange/td_sim_i.h)** — 仿真成交接口；bridge 依赖它而非真实柜台 `Td`。

模块总览与类型表见 **[`src/core/README.md` — `bridge/` 节](../src/core/README.md#bridge)**。

#### 动手练习（由浅入深）

| 步骤 | 命令 / 文件 | 说明 |
|------|-------------|------|
| 1 | `bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py` | 生成/刷新 `replayed_futures/20161111.new` |
| 2 | `bash scripts/run-ploutus.sh python2 src/examples/python/backtest/replay.py` | 确认录播可读（Phase 3 复习） |
| 3 | `bash scripts/run-ploutus.sh python2 src/examples/python/live/trade_server.py` | 回放 + `Strategy`（`start` + `md.run`）+ 示例 conf |
| 4 | Python REPL：`from ploutus import backtest, mkt` | 确认 `backtest` 子模块可 import（需已构建 `libc_mod.so`） |
| 5 | `cd build-ut/ploutus && ./ut "[bridge]"` 或 `ctest … -R ploutus_ut` | C++：[`tests/backtest/`](../tests/backtest/)（**14** 例：smoke/feed/v3/aggregate）；全量用例清单见 [tests/README.md](../tests/README.md) |

`trade_server.py` 走 **Trade Server + Signal Server + Strategy** 实盘/仿真服务链；bridge 走 **录播文件 + td_sim** 统计链，二者不要混为同一 API。

#### Phase 5 常见误区

| 误区 | 说明 |
|------|------|
| **把 `MdReplayer` 当回测** | 只 replay 存 tick 不经过 bridge，没有策略 PnL。 |
| **混淆回测包装和策略类** | `ploutus::bridge::regression_host_t` 是回测包装（以前也叫 `regression_t`）；`ploutus::pricer::strategy::regression_t` 是策略实现。 |
| **bridge 仍用真实 `TdRander`** | bridge 需要 **`td_sim_i`**（仿真 TD），不是连 front 的 CTP `Td`。 |
| **未 build 就 import backtest** | `backtest` 依赖 `libc_mod.so` 中导出的 bridge 符号；先 `build-centos7.sh` 或 `build-replay.sh`。 |
| **Strategy 参数顺序** | `Strategy(name, tradingday, ts, ss)`。 |
| **risk.conf 默认拒单** | 未配 `max_size` 时 Trade Server 拒单、bridge PnL=0；见 [CONFIG.md](CONFIG.md)、[TROUBLESHOOTING.md](TROUBLESHOOTING.md)。 |

#### Phase 5 验收清单

- [ ] 能口述 replay 落盘 vs bridge 回测的数据流差异
- [ ] 能指出 `bridge_t`、`bridge_marketdata_t`、`td_sim_i` 各负责什么
- [ ] 区分 `backtest/bridge/regression_host_t` 与 `pricer/strategy/regression_t`
- [ ] 本地跑通 `generate_replay_sample`（或已有 `20161111.new`）+ `replay.py`
- [ ] `from ploutus import backtest` 无 ImportError
- [ ] （可选）`ploutus_ut` 中 bridge smoke 通过

数据落盘辅助：[`db.py`](../src/python/scripts/db.py) + `src/core/db/filesys/`（与 bridge 统计互补，非同一模块）。

---

### Phase 6：单测与扩展

**目标**：改代码时有测试抓手；加柜台知道改哪里。

1. 贡献流程：[CONTRIBUTING.md](CONTRIBUTING.md)；**单测权威说明**：[tests/README.md](../tests/README.md)（`build-ut`、`ploutus_ut` 用例清单、Catch2 标签、regression/bridge/trade_server/order_handler 专节、CI 对齐）。
2. 单测（Catch2 v1.x，独立 `build-ut/` 与 CI 一致；默认运行不含 `[hide]` 性能用例）：
   ```bash
   bash thirdparty/fetch-vendor.sh --catch-only
   rm -rf build-ut && mkdir -p build-ut && cd build-ut
   cmake .. -DCMAKE_TOOLCHAIN_FILE=../cmake/toolchains/centos7-devtoolset-10.cmake \
     -DPLOUTUS_USE_SYSTEM_LIBS=ON -DPLOUTUS_BUILD_TESTS=ON
   cmake --build . --target ut -j"$(nproc)"
   ctest --output-on-failure -R ploutus_ut
   ```
3. 按标签局部调试（在 `build-ut/ploutus/` 下）：
   ```bash
   ./ut "[regression]"           # 28：strategy（19）+ bridge（9）
   ./ut "[bridge]"               # 14
   ./ut "[bridge][regression][feed]"   # bridge feed 5 例
   ./ut "[bridge][regressionv3]"       # regressionv3 2 例
   ./ut "[bridge][aggregate]"          # bridge_t 聚合 3 例
   ./ut "[trade_server]"          # 51：trade_server_test.cpp 47 例（文件内共 59 例）+ order_split_test.cpp 4 例
   ./ut "[self_trade]"            # 8：rule_chain_t 按合约自成交
   ./ut "[margin]"                # 10：在途 / 持仓保证金（含账本随机不变量）
   ./ut "[reconcile]"             # 2：终态回报对不上账本时查单、人工结单
   ./ut "[trade][position]"       # 2：策略账按 ORD_STS 增量维护，不查 Ts
   ./ut "[trade][reconciliation]" # 2：平仓 / 反手记账
   ./ut "[split]"                 # 8：反手拆单（平仓段 + 开仓段、父子单回报与撤单）
   ./ut "[account_guard]"         # 6：报单 / 撤单笔数、亏损熔断、停止交易
   ./ut "[td_session]"            # 11：柜台断线拒单、重连核对挂单、流水按交易日命名、策略暂停下单、转给 Python 回调
   ./ut "[order_handler]"         # 9：策略侧下单 / 拒单回滚 / 断线暂停 / 按 logical_id 认领回报
   ./ut "[strat_position]"        # 1：position_monitor_t 本地账
   ./ut "[regression][risk]"      # Trade Server 零 max_size 拒单（见 CONFIG risk.conf）
   ```
4. 共享 fixture：`config_fake.h`（`init_conf()` / **`init_conf_zero_risk()`**）、[`strategy/regression_fixture.h`](../tests/strategy/regression_fixture.h)（假 Signal Server、录播 tick 填充）；行为对照 [TRADE_SERVER.md](TRADE_SERVER.md)、[BACKTEST.md](BACKTEST.md) §13。
5. 现有测试样例（按子目录，勿在 `tests/` 根目录找 `*_test.cpp`）：
   - `tests/time/`、`core/`、`trade/`（含 **`trade_server_test.cpp`**）、`md/`、`signal/`
   - `tests/strategy/`（**`regression_smoke_test.cpp`** + `order_handler` 等）、`tests/backtest/`（smoke/feed/v3/aggregate 共 **14** 例）
   - `tests/utils/*_parser_test.cpp`、`middleware/amqp/*`、`middleware/zmq/*`（中间件目标启用时）
6. **新增适配器**：[ADAPTERS.md](ADAPTERS.md) + `src/adapters/<vendor>/` + `cmake/PloutusAdapter.cmake` + `PLOUTUS_BUILD_*`；SDK 放置 [VENDOR_SDK.md](VENDOR_SDK.md)，升级 [ADAPTERS_UPGRADE.md](ADAPTERS_UPGRADE.md)。
7. **录播 CI 冒烟**（非 ut）：[CI_REPLAY.md](CI_REPLAY.md)（`generate_replay_sample` → `MdReplayer`）。
8. **Python 3**：仅规划，见 [PYTHON_MIGRATION.md](PYTHON_MIGRATION.md)。

**验收**：本地能跑通 `ploutus_ut`；改 `trade_server_t` 时 `./ut "[trade_server]"`；改策略/bridge 时 `./ut "[regression]"` / `"[bridge]"`。

---

## 4. 关键入口文件清单（15 个）

| 路径 | 一句话作用 |
|------|------------|
| `CMakeLists.txt` | 唯一 CMake 入口、版本与各 `PLOUTUS_BUILD_*` 开关 |
| `scripts/bootstrap-centos7.sh` | 首次 yum/pip/devtoolset 依赖安装 |
| `scripts/build-centos7.sh` | 配置并编译，产出 `build/ploutus/` |
| `scripts/run-ploutus.sh` | 运行 Python 时的 `LD_LIBRARY_PATH` + libstdc++（见 [scripts/README.md](../scripts/README.md)） |
| `scripts/build-*.sh` | 全量 / minimal / replay 构建（同上） |
| `src/core/protobuf/msg_t.h` | 全链路消息类型枚举 |
| `src/core/interface/sender_i.h` | 核心 IO 抽象：send + receptor 回调 |
| `src/core/trade/server/trade_server_t.h` | 交易服务：下单、查询、策略挂载 |
| `src/core/signal/signal_server_t.h` | 信号服务：行情订阅与因子推送 |
| `src/adapters/ctp/md_exchange_t.h` | CTP 行情适配器（其他柜台同模式） |
| `src/python/scripts/c_mod.py` | ctypes 加载 `libc_mod.so` |
| `src/python/scripts/mkt.py` | Python：`Md`/`Td`/`Ss`/`Ts` 工厂 |
| `src/python/scripts/prc.py` | Python：`Strategy` / `PricerX` |
| `src/examples/python/ploutus_env.py` | 示例统一环境：`PLOUTUS_HOME`、回放路径 |
| `src/examples/python/backtest/replay.py` | 最小可跑示例：回放 + tick dump |
| `src/examples/python/live/trade_server.py` | Ts + Ss + Strategy：`start()` + 回放 |
| `cmake/PloutusAdapter.cmake` | 适配器 SDK 检测、跳过、拷贝到运行时目录 |

---

## 5. 常见误区

| 误区 | 说明 |
|------|------|
| **只设 PYTHONPATH，不设运行时库路径** | `libc_mod.so` 和厂商 `.so` 在 `build/ploutus/`；需 `run-ploutus.sh` 或 `LD_LIBRARY_PATH` 指向该目录。见 [TROUBLESHOOTING.md](TROUBLESHOOTING.md)。 |
| **在仓库里给 libpcap 建 symlink** | gxl2p 可能要 `libpcap.so.0.8`；应在**系统 lib 目录**处理，用 `scripts/check-libpcap.sh`，不要污染 git 树。 |
| **用系统 gcc 4.8 编译或运行** | 需要 **devtoolset-10** 编译；运行 `libc_mod.so` 若报 `CXXABI_1.3.11`，必须用 `run-ploutus.sh` 带上 toolset 的 `libstdc++.so.6`。 |
| **混淆 `libs/` 与 `build/ploutus/`** | 静态库 `.a` 在仓库根 `libs/`；可执行/动态运行时包在 `build/ploutus/`。 |
| **没录播数据就跑 replay** | `replayed_futures/` 可能无样本；用 `generate_replay_sample.py` 生成 `20161111.new`，或设 `PLOUTUS_REPLAY_*`。 |
| **SDK 缺失却以为编译失败** | CMake **跳过**该适配器；Python 里对应 `type` 可能为 `nullptr` + 日志，可 `-DPLOUTUS_BUILD_XXX=OFF` 或 `build-minimal.sh`。 |
| **把 mintrade 和 ploutus 当成两个项目** | 同一代码库：仓库名 mintrade，产物名 ploutus。 |
| **账号文件权限或位置不对** | 柜台账号只在本地 `config/ctp_config.json`（须 `chmod 600`，否则拒绝读取）或 `PLOUTUS_ACCOUNT_*` 环境变量；见 [CONFIG.md § ctp_config.json](CONFIG.md#ctp_configjson)。 |
| **`risk.conf` 未配限额导致全拒单** | 缺 `default_max_size` / `max_net_size` 时默认 **0** → `EXCEED_MAX_POS`；回测 PnL=0 常见原因。见 [CONFIG.md](CONFIG.md) § risk.conf、[TROUBLESHOOTING.md](TROUBLESHOOTING.md)「回测 PnL=0」。 |
| **改 C++ 不跑单测** | 策略 / bridge / Trade Server 已有标签过滤；改完至少 `./ut "[regression]"` 或 `"[trade_server]"`。见 [tests/README.md](../tests/README.md)。 |

---

## 6. 下一步（对照 TODO.md）

**文档与测试基线**：[CONFIG.md](CONFIG.md)、[PROTOBUF.md](PROTOBUF.md)、[ADAPTERS.md](ADAPTERS.md)、[TRADE_SERVER.md](TRADE_SERVER.md)、[VENDOR_SDK.md](VENDOR_SDK.md)（含 query_t）、[CI_REPLAY.md](CI_REPLAY.md)、[BACKTEST.md](BACKTEST.md)、[TROUBLESHOOTING.md](TROUBLESHOOTING.md)、[scripts/README.md](../scripts/README.md)、[tests/README.md](../tests/README.md)；单测用例数以 [tests/README.md](../tests/README.md)「用例规模」为准。

**仍开放的进阶练手**（[TODO.md](../TODO.md) §长期 / 按需）：

- **`regression_t` / bridge 深度用例**（可选）：基线已在 CI；可再补多 conf fixture、更长录播、`spit()` payload 断言。

**长期按需**：Python 3（[PYTHON_MIGRATION.md](PYTHON_MIGRATION.md)）、柜台 SDK 升级（[ADAPTERS_UPGRADE.md](ADAPTERS_UPGRADE.md)）、Ts `SUB_STR`/`ACK_STR`。RPM 打包烟测已在 CI（[packaging/README.md](../packaging/README.md)）。

---

## 建议的第一周节奏（浓缩）

| 天 | 内容 |
|----|------|
| Day 1 | Phase 0：`bootstrap-centos7.sh` + `build-centos7.sh` + `run-ploutus.sh` import smoke |
| Day 2 | Phase 1–2：`MODULES.md` + [CONFIG.md](CONFIG.md) skim + [PROTOBUF.md](PROTOBUF.md) + `sender_i` / [TRADE_SERVER.md](TRADE_SERVER.md) |
| Day 3 | Phase 3：`generate_replay_sample` → `replay.py` → `trade_server.py`（[CI_REPLAY.md](CI_REPLAY.md) 对照） |
| Day 4 | Phase 4：`mkt.py`/`prc.py` + `Strategy(name, day, ts, ss)` + `regression_t.h` + 四类 conf |
| Day 5 | Phase 5–6：[BACKTEST.md](BACKTEST.md) + bridge 阅读顺序 + [tests/README.md](../tests/README.md) + `./ut "[regression]"` |

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **文档总索引** | [docs/README.md](README.md) |
| **模块术语** | [MODULES.md](MODULES.md) |
| **全链路业务** | [E2E_PIPELINE.md](E2E_PIPELINE.md) |
| **通信模型** | [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md) |
| **因子 → 下单** | [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) |
| **回测** | [BACKTEST.md](BACKTEST.md) |
| **排错** | [TROUBLESHOOTING.md](TROUBLESHOOTING.md) |
| **贡献与单测** | [CONTRIBUTING.md](CONTRIBUTING.md)、[tests/README.md](../tests/README.md) |
