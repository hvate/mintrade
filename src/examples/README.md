# examples — 示例与联调脚本

> **本文件是 Python/C++ 示例脚本的权威索引**（48 个 Python 脚本、环境变量、覆盖度矩阵、逐脚本说明）。构建命令见 [scripts/README.md](../../scripts/README.md)；带因子回测见 [BACKTEST.md](../../docs/BACKTEST.md)。

`src/examples/` 按语言分子目录：

| 目录 | 内容 |
|------|------|
| [`python/`](python/) | **Python 2.7 + ploutus** 联调示例：柜台连接、回放、Ts/Ss/prc、ZMQ/AMQP、conf 与录播工具 |
| [`cpp/`](cpp/) | **C++** 回测 demo（共 **36** 个 `demo_*` 源文件，见 [cpp/README.md](cpp/README.md)） |

Python 脚本、示例 conf 与默认录播目录均在 **`src/examples/python/`**。`src/examples/replayed_futures` 为指向 `examples/python/replayed_futures` 的兼容符号链接；旧路径 `src/examples/<script>.py` 已迁移，请改用 `src/examples/python/<script>.py`。

上述示例**不是**完整自动化测试（C++ 单测约 50 例在 [`tests/`](../tests/)，见 [tests/README.md](../tests/README.md)），也**不能**替代 [LEARNING.md](../../docs/LEARNING.md)、[MODULES.md](../../docs/MODULES.md) 与根目录 README。

> 模块中文名与目录对照见 **[MODULES.md](../../docs/MODULES.md)**（如 `pricer/` = 策略与 Research 层，`mkt` = 行情与交易接入）。

---

## 环境与运行方式

### 构建

在仓库根目录先完成构建（产出 `build/ploutus/libc_mod.so`）。命令与脚本说明见 **[scripts/README.md](../../scripts/README.md)**（`build-centos7.sh` / `build-minimal.sh` / `build-replay.sh`）。

### 推荐启动方式

**一律优先**使用 `run-ploutus.sh`（设置 `PLOUTUS_HOME`、`LD_LIBRARY_PATH`、devtoolset `libstdc++`）：

```bash
cd /path/to/mintrade
bash scripts/run-ploutus.sh python2 src/examples/python/replay.py
```

### `ploutus_env.py`

各脚本在 `import ploutus` 前调用 `ploutus_env.setup()`，默认将运行时解析为 **`../../build/ploutus`**（相对本目录）。建议显式导入子模块（`from ploutus import mkt, db, prc, log`），避免 `from ploutus import *` 间接拉起 `symbol_info_process`（依赖 numpy/pandas）。

| 变量 | 作用 |
|------|------|
| `PLOUTUS_HOME` / `PLOUTUS_BUILD` | Ploutus 运行时目录（含 `libc_mod.so` 与 `ploutus` 包） |
| `PLOUTUS_REPLAY_DIR` | 录播 tick 目录（默认 `src/examples/python/replayed_futures/`） |
| `PLOUTUS_REPLAY_FILE` | 默认录播文件名（默认 `20161111.new`） |
| `PLOUTUS_CONFIG_DIR` | 策略/信号配置目录（默认 `src/examples/python/`） |
| `PLOUTUS_CTP_LIB` | CTP 厂商 `lib` 目录（可选；未设时 `setup()` 会扫描 `src/adapters/*/v*/lib/`） |

`ploutus_env.setup()` 会自动把 **`build/ploutus`** 以及含 `.so` 的 **`src/adapters/*/v*/lib/`** 前置到 `LD_LIBRARY_PATH`（与 `scripts/run-ploutus.sh` 中 CTP 等厂商库行为一致），仅添加磁盘上存在的路径并去重。仍推荐用 `run-ploutus.sh` 统一 devtoolset 与 `PATH`。

手动设置库路径（一般不必）：

```bash
export LD_LIBRARY_PATH="$(pwd)/build/ploutus:${LD_LIBRARY_PATH}"
python2 src/examples/python/replay.py
```

也可：`cd build && python2 setup.py install --force`（见根目录 README）。

### 实盘 / 模拟账号

多数柜台脚本内仍写死 **front / 用户 / 密码**（历史联调用）。上线前请改为环境变量或本地未入库配置，**勿将真实口令提交 Git**。CTP 类示例可参考 SimNow 等模拟环境；无 CTP SDK 时 `mkt.Md(..., type=mkt.Md.CTP)` 会在日志中出现 `MD adapter not built or unknown type (type=0)`，需安装 `src/adapters/ctp/` 下厂商 SDK 后重编，或改用 `AmqMd` / 回放。

---

## 目录清单

| 类型 | 路径 |
|------|------|
| Python 脚本 | `*.py`（见下表） |
| 配置 / 模板 | `ploutus.json`, `template.json`, `all_vars_list.conf`, `signals.conf`, `symbol_list.conf`, `strategy.conf`, `risk.conf` |
| 合约列表 | `instrs.txt` |
| ZMQ 地址 | `zmqaddr.py` |
| 录播数据 | `replayed_futures/`（含 `20161111.new` 小样；大文件 `20161111` 可选） |
| AMQP 落盘 | `amq_futures/`（`amqmd.py` 运行后生成） |
| ZMQ 落盘 | `zmq_futures/`（`zmqmd.py` / `demo_zmqmd` 运行后生成；`<YYYYMMDD>/` 子目录） |
| 文档 | 本文件 `README.md` |

仓库内 **无** `ctp.py`；CTP 行情/下单见 `test_ctp.py` 及 AMQP/ZMQ 服务端脚本。

---

## 分类总览

| 分类 | 脚本 | 说明 |
|------|------|------|
| **回放 · 因子回测** | `run_factor_replay.py`, `dump_market_update.py`, `run_factor_backtest.py` | 带 Ss 因子 + Strategy 或 `RegressionFast`（见 [BACKTEST.md](../../docs/BACKTEST.md)） |
| **信号 · Ss 专项** | `list_signals_conf.py`, `dump_market_update.py`, `print_market_update_factors.py`, `cpp/demo_signal_single_factor`, `cpp/demo_signal_factor_print`, `cpp/demo_signal_local_sub` | 校验 conf → 单因子/远程链/本地脉冲 → 落盘/只读查看（见 [signal/README.md](../core/signal/README.md)、[algorithm/README.md](../core/signal/algorithm/README.md)） |
| **行情 · 回放** | `replay.py`, `test_pricerx.py`, `mddata.py`, `binary2mddata.py`, `legacy2mddata.py` | `MdReplayer`、protobuf 解析与格式转换 |
| **行情 · 实盘适配器** | `test_ctp.py`, `xtp.py`, `rem.py`, `rem_md_depth.py`, `ustp.py`, `oes.py`, `dfitc.py` | 各 `mkt.Md` + `TickDumper`（REM 深度经 Md，非 Td query） |
| **行情 · L2/深度** | `md_l2_template.py`, `sipui.py`, `remd.py`, `gxmd.py`, `gxl2p.py`, `dcel2.py`, `oescap.py`, `ustpl2.py` | L2/深度 `Md` + `TickDumper`（`PLOUTUS_<VENDOR>_MD_*`；见 [ADAPTERS.md](../../docs/ADAPTERS.md)） |
| **行情 · 中间件** | `amqsvr.py`, `amqmd.py`, `zmqsvr.py`, `zmqmd.py`, `zmqaddr.py` | CTP→RabbitMQ / ZMQ，客户端落盘 |
| **交易 · 下单/查询** | `test_ctp.py`, `console.py`, `cancel_order.py`, `rem_trade.py`, `xtp_trade.py`, `ustp_trade.py`, `tdrand.py` | `PricerX` / `Tcon` / `CondTrader` / `TdRander` |
| **交易 · 交易服务 (Ts)** | `trade_server.py`, `trade_server_v2.py`, `trade_server_test.py`, `test_trade_server_replay.py` | `mkt.Ts` + `mkt.Ss` + `prc.Strategy(...)` + 示例 conf |
| **策略层 · 落盘 (prc)** | `replay.py`, 各 `*_futures` 目录脚本 | `TickDumper` + `db.FileSysDb` |
| **策略层 · 查询 (prc)** | `query_contract.py`, `query_position_real.py`, `get_contract_query_config.py`, `get_position_config.py` | `QueryDumper` |
| **配置 / 工具** | `ploutus_env.py`, `test_conf.py`, `generate_replay_sample.py`, `verify_replay_sample.py`, `python_server.py` | 路径、conf 导出、录播生成/校验、TCP 包装子进程 |

---

## 逐脚本说明（一行）

| 脚本 | 用途 |
|------|------|
| `ploutus_env.py` | 解析 `PLOUTUS_HOME`、录播路径、`LD_LIBRARY_PATH`，`setup()` 供其他示例 import 前调用 |
| `replay.py` | **入门推荐**：`MdReplayer` + `TickDumper` + `FileSysDb`，回放默认 `20161111.new` |
| `generate_replay_sample.py` | 生成符合 `MdReplayer` 的长度前缀 protobuf 小样（`20161111.new`） |
| `run_factor_replay.py` | **路径 A 因子回测**：`MdReplayer` → `Ss` → `Ts` → `Strategy`；实时算因子 + PnL（见 [BACKTEST.md](../../docs/BACKTEST.md)） |
| `dump_market_update.py` | **路径 B 阶段 1**：tick → `Ss` → `SignalDumper` → `*.market_update` |
| `run_factor_backtest.py` | **路径 B 阶段 2**：`backtest.RegressionFast` 读 `*.market_update` + tick 定价；PnL/成交统计 |
| `list_signals_conf.py` | 列出 `signals.conf` 条目并校验 `port`/`dep` 与 `symbol_list.conf`（不启动 Ss） |
| `print_market_update_factors.py` | 只读打印 `*.market_update` 中每条记录的因子名与数值 |
| `verify_replay_sample.py` | 校验录播文件记录格式与字段 |
| `mddata.py` | 只读打印录播文件中 tick 的合约、价、时间戳 |
| `binary2mddata.py` | 同 `mddata.py`，打印完整 `market_data_t` |
| `legacy2mddata.py` | 将旧版 `legacy_market_data_t` 录播转换为现行 `market_data_t` 格式 |
| `test_ctp.py` | CTP `Md`+`Td` + 自定义 `PricerX` 报单/回报（含硬编码 SimNow 类参数） |
| `xtp.py` | XTP 行情 + `TickDumper`，合约来自 `instrs.txt` |
| `rem.py` | REM 行情 + `TickDumper` |
| `rem_md_depth.py` | REM 期货 L5 五档（`mkt.Md.REM`；勿对 Td 发 `query_depth`） |
| `ustp.py` | USTP 行情 + `TickDumper` |
| `oes.py` | OES L2 行情 + `TickDumper`（`PLOUTUS_OES_MD_*` 环境变量） |
| `sipui.py` | SIPUI L2 行情 + `TickDumper` |
| `remd.py` | REMD 证券深度 + `TickDumper` |
| `dfitc.py` | DFITC XSPEED 期货 L1 + `TickDumper` |
| `gxmd.py` / `gxl2p.py` / `dcel2.py` / `oescap.py` / `ustpl2.py` | 各 L2 柜台最小落盘（`adapter_md_dump.py`） |
| `adapter_md_dump.py` | 各柜台 Md dump 共享 helper（非直接运行） |
| `amqsvr.py` | `AmqSvr`：上游 CTP `Md` → RabbitMQ（见 [AMQP.md](../../docs/AMQP.md)） |
| `amqmd.py` | `AmqMd` 订阅 + `TickDumper` 写入 `amq_futures/` |
| `zmqsvr.py` | CTP `Md` → `ZmqSvr`（地址见 `zmqaddr.py`） |
| `zmqmd.py` | `ZmqMd` 客户端 + `TickDumper` |
| `zmqaddr.py` | ZMQ `PUB_ADDR` / `SVR_ADDR` 常量（默认 `ipc://zmq_pub`、`ipc://zmq_svr`） |
| `console.py` | USTP `Td` + `Tcon` 下一笔 IOC 开仓示例 |
| `cancel_order.py` | USTP `Tcon` 下单并提示撤单用法 |
| `rem_trade.py` | REM `Md`+`Td` + `Tcon` 报单 |
| `xtp_trade.py` | XTP `Md`+`Td` + `CondTrader` 条件单 |
| `ustp_trade.py` | USTP `CondTrader` |
| `tdrand.py` | `TdRander` 随机成交率模拟 + `Tcon` 多笔 IOC |
| `test_pricerx.py` | `PricerX`：回放订阅 + `place_order` |
| `cpp/demo_historical_tick_replay` | **C++** 历史 tick 回放：`MdReplayer` → `Ss` → `Ts` → `regression`（同 `run_factor_replay.py`） |
| `cpp/demo_regression_construct` | **C++** 仅构造 `regression_t`（smoke，不 replay） |
| `cpp/demo_pricer_order_handler` | **C++** `order_handler_t` 本地订阅 + 短回放 + 报单 |
| `cpp/demo_strategy_dry_run` | **C++** 全链路 regression + Td dry-run（只日志、拒单） |
| `cpp/demo_market_update_backtest` | **C++** 录播/实盘会话 `market_update` + `RegressionFast`（同 `run_factor_backtest.py`） |
| `cpp/demo_live_trading_system` | **C++** 实盘交易系统骨架：Ss + Ts + regression + 持仓/PnL/状态（tick 录播作行情源） |
| `cpp/demo_tick_replay_dump` | **C++** `MdReplayer` + `TickDumper`（同 `replay.py`） |
| `cpp/demo_dump_market_update` | **C++** 录制 `*.market_update`（同 `dump_market_update.py`） |
| `cpp/demo_signal_single_factor` | **C++** 单因子 Ss：远程 `SUB_SIG` 一条，`PLOUTUS_SIGNAL_NAME` |
| `cpp/demo_signal_factor_print` | **C++** 独立 Ss：远程 `SUB_SIG` + 回放 tick，stdout 打印 `PUB_SIG` 因子链 |
| `cpp/demo_signal_local_sub` | **C++** 本地 `SUB_SIG` + pinger 空脉冲，读 `signal_t` 缓存 |
| `cpp/demo_verify_replay_sample` | **C++** 校验 `*.new` 录播（同 `verify_replay_sample.py`） |
| `cpp/demo_pricerx_callback` | **C++** callback pricer（同 `test_pricerx.py`） |
| `cpp/demo_td_console_orders` | **C++** `TdRander` + `Tcon`（同 `tdrand.py`） |
| `cpp/demo_rem_md_dump` | **C++** REM `Md` L5 → `TickDumper`（同 `rem.py` / `rem_md_depth.py`；`PLOUTUS_BUILD_REM=ON`） |
| `cpp/demo_rem_td_query` | **C++** REM `Td` Pos·Instr·Comm 查询（同 `query_*.py` + `mkt.Td.REM`；`PLOUTUS_BUILD_REM=ON`） |
| `cpp/demo_oes_md_dump` | **C++** OES L2 → `TickDumper`（同 `oes.py`；`PLOUTUS_BUILD_OES=ON`） |
| `cpp/demo_dfitc_md_dump` | **C++** DFITC XSPEED → `TickDumper`（同 `dfitc.py`；`PLOUTUS_BUILD_DFITC=ON`） |
| `cpp/demo_md_l2_dump` | **C++** 统一 L2/深度落盘（同 `md_l2_template.py` / `sipui.py` 等） |
| `trade_server.py` | `TdRander` + `MdReplayer` + `Ts`/`Ss` + `Strategy`（`regression.smoke`，默认 `20161111.new`） |
| `trade_server_v2.py` | 同上，`strat.start()` 已打开 |
| `trade_server_test.py` | 回放 + `rb.1` 策略，加载 `signals.conf` / `symbol_list.conf` / `strategy_info.conf` |
| `test_trade_server_replay.py` | 回放 + `Strategy` 骨架，逻辑多注释 |
| `test_script.py` | 回放 + `rb.test` 策略并 `sim_md.run()` |
| `query_contract.py` | CTP `QueryDumper` 按合约 `query_comission` dump |
| `query_position_real.py` | CTP 持仓查询 dump（`QueryDumper.query_position()`） |
| `get_contract_query_config.py` | 批量合约手续费查询写库 |
| `get_position_config.py` | 合约+持仓查询并生成「昨仓」配置 JSON |
| `test_conf.py` | `conf.add` / `conf.dump` 演示（`all_vars_list.conf` → `new.conf`） |
| `python_server.py` | TCP 端口转发子进程 stdin/stdout（远程 REPL 用） |
| `instrs.txt` | `TickDumper` / AMQP-ZMQ 客户端用的合约列表 |
| `ploutus.json` | 策略/变量 JSON 模板（与 C++ regression 配置对应） |
| `template.json` | 另一套配置模板 |
| `all_vars_list.conf` | `test_conf.py` 使用的变量列表示例 |

---

## 按类别运行示例

### 回放 + 落盘（无需实盘）

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py   # 可选：重新生成小样
bash scripts/run-ploutus.sh python2 src/examples/python/verify_replay_sample.py
bash scripts/run-ploutus.sh python2 src/examples/python/replay.py
```

录播目录：`replayed_futures/`（或 `PLOUTUS_REPLAY_DIR`）。仓库可含 `20161111.new`；完整日文件需自行准备。

### Signal Server 专项（Ss / signals.conf）

由浅入深，与 [signal/README.md](../core/signal/README.md) §16、[algorithm/README.md](../core/signal/algorithm/README.md)、[LEARNING.md](../../docs/LEARNING.md) Phase 3 §9 一致：

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/list_signals_conf.py
bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py   # rb20161111.new
cmake --build build --target demo_signal_single_factor demo_signal_factor_print demo_signal_local_sub -j
PLOUTUS_CONFIG_DIR=src/examples/python ./build/bin/demo_signal_single_factor
PLOUTUS_CONFIG_DIR=src/examples/python ./build/bin/demo_signal_factor_print
PLOUTUS_CONFIG_DIR=src/examples/python ./build/bin/demo_signal_local_sub
bash scripts/run-ploutus.sh python2 src/examples/python/dump_market_update.py
bash scripts/run-ploutus.sh python2 src/examples/python/print_market_update_factors.py
```

### Trade Server 骨架

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/trade_server.py
```

理解 `mkt.TdRander` → `mkt.Ts` / `mkt.Ss` → `prc.Strategy` 的组装即可；完整 regression 需对齐当前 `Strategy(strategy_name, tradingday, ts, ss)` API 并提供 `ploutus.json` 等配置（见 [LEARNING.md](../../docs/LEARNING.md) Phase 4）。

### RabbitMQ（AMQP）

先安装并启动 RabbitMQ，再构建时开启 `PLOUTUS_BUILD_AMQP`（默认 ON）。步骤见 **[AMQP.md](../../docs/AMQP.md)**。

```bash
# 终端 1：CTP → AMQP
bash scripts/run-ploutus.sh python2 src/examples/python/amqsvr.py

# 终端 2：AMQP → 本地 FileSysDb
bash scripts/run-ploutus.sh python2 src/examples/python/amqmd.py
```

`amqsvr.py` 若 segfault：用 `run-ploutus.sh`、避免系统旧版 `site-packages/ploutus`、确认 CTP 已编入 `libc_mod`。

### ZeroMQ

需 **zeromq-devel** 或 CMake **`PLOUTUS_BUILD_ZMQ=ON`**（`build-replay.sh` 默认 OFF）。地址在 `zmqaddr.py`。架构、双通道 socket、Python/C++ API 与排错见 **[ZMQ.md](../../docs/ZMQ.md)**。

**Python**（CTP 上游；终端 1 须先启动）：

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/zmqsvr.py   # 终端 1
bash scripts/run-ploutus.sh python2 src/examples/python/zmqmd.py    # 终端 2 → zmq_futures/<day>/
```

**C++ 录播联调**（无需 CTP；可从仓库根运行 `build/bin/demo_*`，见 [cpp/README.md](cpp/README.md) § ZeroMQ）：

```bash
bash scripts/build-replay.sh -DPLOUTUS_BUILD_ZMQ=ON
cmake --build build --target demo_zmqsvr demo_zmqmd -j

# 终端 1
build/bin/demo_zmqsvr
# 终端 2
build/bin/demo_zmqmd
```

**C++ CTP 上游**（须 `PLOUTUS_BUILD_CTP=ON` + `PLOUTUS_CTP_CONFIG` 或 `PLOUTUS_CTP_MD_*`；`PLOUTUS_CONFIG_DIR=src/examples/python`，勿用 `build/ploutus`）：

```bash
export PLOUTUS_CONFIG_DIR=src/examples/python
export PLOUTUS_CTP_CONFIG=$PWD/my_ctp_md.json
build/bin/demo_zmqsvr_ctp   # 终端 1
build/bin/demo_zmqmd         # 终端 2
```

### 柜台实盘（自备账号与 SDK）

```bash
# CTP 下单/回报
bash scripts/run-ploutus.sh python2 src/examples/python/test_ctp.py

# 仅行情落盘
bash scripts/run-ploutus.sh python2 src/examples/python/xtp.py    # 改 ip/user/password
bash scripts/run-ploutus.sh python2 src/examples/python/rem.py
bash scripts/run-ploutus.sh python2 src/examples/python/rem_md_depth.py   # REM L5 深度（Md 订阅）
bash scripts/run-ploutus.sh python2 src/examples/python/ustp.py
export PLOUTUS_OES_MD_IP=tcp://host:port PLOUTUS_OES_MD_USER=... PLOUTUS_OES_MD_PASSWORD=...
bash scripts/run-ploutus.sh python2 src/examples/python/oes.py
```

---

## 与项目模块的对应关系

| 项目区域（目录） | 推荐中文名 | examples 覆盖情况 |
|------------------|------------|-------------------|
| `src/adapters/ctp` | CTP 柜台 | **已覆盖**（`test_ctp.py`，AMQP/ZMQ 上游，查询脚本） |
| `src/adapters/xtp` | XTP | **已覆盖**（`xtp.py`, `xtp_trade.py`） |
| `src/adapters/rem` | REM | **已覆盖**（`rem.py`, `rem_md_depth.py`, `rem_trade.py`；C++：`demo_rem_md_dump`, `demo_rem_td_query`） |
| `src/adapters/ustp` | USTP | **已覆盖**（`ustp.py`, `ustp_trade.py`, `console.py`, `cancel_order.py`） |
| `src/adapters/oes` | OES 证券 | **已覆盖**（`oes.py`；C++：`demo_oes_md_dump`） |
| `src/adapters/dfitc` | DFITC 飞马 | **已覆盖**（`dfitc.py`；C++：`demo_dfitc_md_dump`；L2：`demo_md_l2_dump`） |
| `src/adapters/dcel2`, `gxl2p`, `gxmd`, `oescap`, `remd`, `sipui`, `ustpl2` | 各 L2/深度柜台 | **已覆盖**（各 `*.py` + `demo_md_l2_dump`；矩阵见 [ADAPTERS.md](../../docs/ADAPTERS.md)） |
| `src/middleware/amqp` | RabbitMQ 行情中继 | **已覆盖**（`amqsvr.py`, `amqmd.py`） |
| `src/middleware/zmq` | ZeroMQ 行情中继 | **已覆盖**（`zmqsvr.py`, `zmqmd.py`） |
| `src/core/exchange` | 交易所接入层（含回放） | **已覆盖**（`MdReplayer`） |
| `src/core/db/filesys` | 文件 journal 落盘 | **已覆盖**（广泛） |
| `src/core/pricer` | 策略与 Research 工具层 | **部分**（`TickDumper`/`QueryDumper`/`CondTrader`/`PricerX`/`Tcon`；无 Signal/Model/Delay/PlaceOrder 示例） |
| `src/core/pricer/strategy` | 策略执行（regression） | **部分**（`trade_server*.py`、`run_factor_replay.py`；C++：`demo_regression_construct`、`demo_pricer_order_handler`、`demo_strategy_dry_run`；细节见 [strategy/README.md](../core/pricer/strategy/README.md)） |
| `src/core/fix` | FIX 消息类型（WIP） | **未覆盖**（`broker_t` 未编入默认构建） |
| `src/core/trade` | 交易服务 (Ts) | **部分**（`trade_server*.py` + `prc.Strategy`） |
| `src/core/signal` | 信号服务 (Ss) | **部分**（`list_signals_conf.py`、`dump_market_update.py`、`print_market_update_factors.py`、`demo_signal_single_factor`、`demo_signal_factor_print`、`demo_signal_local_sub`；架构见 [signal/README.md](../core/signal/README.md)、[algorithm/README.md](../core/signal/algorithm/README.md)） |
| `src/core/bridge` | 回测桥接层 | **部分**（`run_factor_backtest.py` + `backtest.RegressionFast`；C++ 见 `demo_*` 与 [BACKTEST.md](../../docs/BACKTEST.md)） |
| `src/python/scripts/strategy/` | 纯 Python 策略子包 | **无** |
| `src/python/scripts/symbol_info_process.py` | 合约信息运维 | **无** |
| `src/python/scripts/simulator.py` | 仿真 Md/Td | **无** |
| `tests/` | C++ 单元测试 | **不重叠**（约 50 例；见 [tests/README.md](../tests/README.md)） |

---

## 覆盖度矩阵

图例：**已覆盖** = 有可直接运行的示例；**部分** = 相关概念出现但脚本过时、缺依赖或仅覆盖子集；**未覆盖** = 无对应 example。

| 能力 / 模块（推荐中文名） | 状态 | 代表脚本或说明 |
|---------------------------|------|----------------|
| CTP 行情 Md / 交易 Td | 已覆盖 | `test_ctp.py`, 查询类 |
| XTP / REM / USTP / OES 接入 | 已覆盖 | `xtp.py`, `rem.py`, … |
| 其他适配器（DFITC / SIPUI / GXMD 等） | 已覆盖 | 各 `*.py` + [`md_l2_template.py`](python/md_l2_template.py) + C++ `demo_md_l2_dump` |
| 回放 `MdReplayer`（exchange） | 已覆盖 | `replay.py` |
| 仿真 `SimMd` / `SimTd` | 未覆盖 | 见 `simulator.py` |
| 模拟成交 `TdRander` | 已覆盖 | `tdrand.py`, `trade_server*.py` |
| Tick 落盘 `TickDumper`（prc） | 已覆盖 | `replay.py`, 各柜台脚本 |
| 查询落盘 `QueryDumper`（prc） | 已覆盖 | `query_contract.py`, `get_contract_query_config.py` 等 |
| 条件单 `CondTrader`（prc） | 已覆盖 | `xtp_trade.py`, `ustp_trade.py` |
| 回调 `PricerX` / 控制台 `Tcon`（prc） | 已覆盖 | `test_pricerx.py`, `test_ctp.py`, `console.py` |
| C++ 策略 `Strategy` + regression | 部分 | `trade_server*.py`；完整实盘需自备 conf |
| 信号/模型落盘（prc） | 部分 | `dump_market_update.py`（`SignalDumper`）；无独立 `ModelDumper` 示例 |
| 交易服务 Ts / 信号服务 Ss（mkt） | 部分 | `trade_server*.py`、`run_factor_replay.py`；独立 Ss 见 `demo_signal_*`、`dump_market_update.py` |
| RabbitMQ / ZeroMQ 行情中继 | 已覆盖 | `amq*`, `zmq*` |
| 文件库 `FileSysDb`（db） | 已覆盖 | 多数落盘脚本 |
| 回测桥 bridge / `DataAnalyzer` | 部分 | `run_factor_backtest.py`（`RegressionFast`）；无 `DataAnalyzer` 专用脚本 |
| Python `strategy/` 子包 | 未覆盖 | `intraday_breakout` 等 |
| 合约信息运维 `symbol_info_process` | 未覆盖 | `src/python/scripts/` |
| C++ 单元测试 | 未覆盖（examples 为联调脚本） | `tests/` — [tests/README.md](../tests/README.md)（`ploutus_ut`、Catch2 标签） |

### 诚实覆盖度估计（约）

按「可运行集成点」粗算（非代码行数）：

| 维度 | 约覆盖 |
|------|--------|
| `src/adapters/`（13 个柜台目录） | **~100%**（13/13 有 Python 最小 Md 示例；C++ 见各 `demo_*_md_dump` / `demo_md_l2_dump`） |
| `src/middleware/` | **~100%**（amqp + zmq 均有 server/client） |
| 行情链路（回放 + 中间件 + 已列适配器） | **~55%** |
| 交易服务 Ts + 策略层 prc 公开 API | **~50%**（缺 Signal/Model/Delay/PlaceOrder 与 SimMd） |
| Ts + Ss + regression 端到端 | **~45%**（`run_factor_replay.py` + trade_server 系列 + conf） |
| `src/python/scripts/` 运维与策略子包 | **~15%** |
| `src/core/bridge` 回测 | **~25%**（路径 B + `RegressionFast`；无 `DataAnalyzer` 示例） |
| **整体（对全仓库可演示能力）** | **约 40–45%** |

examples 的价值在于 **联调路径与最小可运行片段**；深度行为以 `tests/` 与阅读 `src/core/` 为准。

---

## 过时脚本与已知问题

1. **硬编码账号**  
   `test_ctp.py`、`amqsvr.py`、`zmqsvr.py`、`get_position_config.py`、`query_*.py` 等含明文 front/用户/密码，仅作历史参考，运行前请替换。

2. **REM 独立 C++ 样例**（`src/adapters/rem/demo/rem_trade_demo.cpp`）  
   不经过 `libc_mod`、不参与主 CMake；与主工程 `demo_rem_md_dump` / `demo_rem_td_query` 及 `rem_trade.py` 互补。需 REM SDK 与单独编译（见该目录 `README.md`）。

3. **`from ploutus import *`**  
   `zmqmd.py`、`amqmd.py` 等仍使用 star import；新脚本建议显式导入，与 `replay.py` 一致。

---

## 录播数据（`replayed_futures/`）

| 文件 | 说明 |
|------|------|
| `20161111.new` | 小样（可由 `generate_replay_sample.py` 生成） |
| `20161111` | 较大录播（可选，用于压力/长回放） |

`replay.py` / `test_pricerx.py` 通过 `ploutus_env.replay_file()` 定位文件。自备数据时设置 `PLOUTUS_REPLAY_DIR` / `PLOUTUS_REPLAY_FILE`。

---

## 相关文档

- **文档总索引**：[docs/README.md](../../docs/README.md)
- 模块术语表：[MODULES.md](../../docs/MODULES.md)
- **全链路业务**：[E2E_PIPELINE.md](../../docs/E2E_PIPELINE.md)
- **Signal Server**：[signal/README.md](../core/signal/README.md)、[algorithm/README.md](../core/signal/algorithm/README.md)
- **因子 → 下单**：[SIGNAL_TO_ORDER.md](../../docs/SIGNAL_TO_ORDER.md)
- **策略/信号/风控配置**：[CONFIG.md](../../docs/CONFIG.md)
- **Strategy 执行层**：[pricer/strategy/README.md](../core/pricer/strategy/README.md)（C++ demo：`demo_regression_construct`、`demo_pricer_order_handler`、`demo_strategy_dry_run`）
- **Pricer 层总览**：[pricer/README.md](../core/pricer/README.md)
- **带因子完整回测**：[BACKTEST.md](../../docs/BACKTEST.md)
- 学习路径与推荐顺序：[LEARNING.md](../../docs/LEARNING.md)（Phase 3 指向本目录）
- RabbitMQ 与 AMQP 示例：[AMQP.md](../../docs/AMQP.md)
- ZeroMQ 示例：[ZMQ.md](../../docs/ZMQ.md)
- **Trade Server 行为**：[TRADE_SERVER.md](../../docs/TRADE_SERVER.md)
- **录播冒烟**：[CI_REPLAY.md](../../docs/CI_REPLAY.md)
- 排错：[TROUBLESHOOTING.md](../../docs/TROUBLESHOOTING.md)
- 脚本索引：[scripts/README.md](../../scripts/README.md)
- 适配器 SDK 放置：[VENDOR_SDK.md](../../docs/VENDOR_SDK.md)
- **L2/深度能力矩阵**：[ADAPTERS.md](../../docs/ADAPTERS.md)
- 根目录构建与目录结构：仓库根 [README.md](../../README.md)

---

## 快速选型

| 目标 | 脚本 |
|------|------|
| 第一次跑通 ploutus | `replay.py` |
| 带因子策略回测（路径 A） | `run_factor_replay.py` |
| 两阶段 bridge 回测（路径 B） | `dump_market_update.py` → `run_factor_backtest.py` |
| 自定义行情/订单回调 | `test_pricerx.py` |
| CTP 实盘下单 | `test_ctp.py`（改参数） |
| 行情经 RabbitMQ 转发 | `amqsvr.py` + `amqmd.py` |
| 行情经 ZMQ 转发 | `zmqsvr.py` + `zmqmd.py` |
| 生成/检查录播文件 | `generate_replay_sample.py`, `verify_replay_sample.py` |
| 理解 Trade Server 组装 | `trade_server.py`（再对照当前 `prc.Strategy` API） |
