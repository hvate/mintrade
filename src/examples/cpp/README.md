# C++ 回测 / 实盘骨架 Demo

共 **37** 个可执行 `demo_*`（CMake `cpp_demos`；部分需对应 SDK / 中间件才编入），在仓库根目录运行。可执行文件统一输出到 `build/bin/`，源码按用途分子目录：

| 子目录 | 内容 |
|--------|------|
| [`live/`](live/) | CTP 实盘（`demo_ctp_live`、`demo_ctp_signal_live`）、AMQP / ZMQ 行情服务、实盘系统骨架 `demo_live_trading_system`（录播代行情源） |
| [`backtest/`](backtest/) | 录播回放、因子 / bridge 回测、录播生成与校验、Ss 与策略在录播上的演示 |
| [`adapters/`](adapters/) | CTP 以外的柜台行情 / 查询 dump（XTP、REM、USTP、L2 通用） |
| [`tools/`](tools/) | 配置校验、查询落盘、条件单、控制台下单 |
| 本目录 | 共用头文件 `demo_common.hpp`、`demo_ctp_*.hpp`、`demo_query_mock_td.hpp` 和 `fixtures/` |

`build-replay.sh` 默认构建 **24** 个离线 demo（`core` 分组；无 AMQP / ZMQ / 厂商 SDK）；CTP 另需 `PLOUTUS_BUILD_CTP=ON` 且 SDK 在树内；中间件类另需 `PLOUTUS_BUILD_AMQP` / `PLOUTUS_BUILD_ZMQ`；厂商 Md/Td 见各 `PLOUTUS_BUILD_*=ON`。

## Python ↔ C++ 对照

| C++ 可执行文件 | Python 脚本 | 管线概要 |
|----------------|---------------|----------|
| `demo_historical_tick_replay` | `run_factor_replay.py` | tick → Ss → Ts → regression |
| `demo_market_update_backtest` | `run_factor_backtest.py` | `*.market_update` → RegressionFast |
| `demo_live_trading_system` | `trade_server.py` | tick → Ss → Ts → regression（监控输出） |
| `demo_ctp_live` | `test_ctp.py` / 实盘 | CTP 实盘：Md → Ss → 策略 → Ts → Td，支持多个交易账户（见下文） |
| `demo_ctp_signal_live` | — | **CTP Md 实时行情** → Ss → 单因子 `PUB_SIG` 写入文本 log（无 Td） |
| `demo_tick_replay_dump` | `replay.py` | tick → TickDumper → FileSysDb |
| `demo_dump_market_update` | `dump_market_update.py` | tick → Ss → SignalDumper → `*.market_update` |
| `demo_signal_factor_print` | — | tick → Ss（无 Ts/Strategy）；远程 `SUB_SIG`，打印 `PUB_SIG` |
| `demo_signal_local_sub` | — | tick → Ss；本地 `SUB_SIG` + `pinger_t` 空脉冲，读 `signal_t` 缓存 |
| `demo_signal_single_factor` | — | tick → Ss；远程 `SUB_SIG` 单因子（`PLOUTUS_SIGNAL_NAME`） |
| `demo_bar_factor` | — | tick → 时间 K 线（`update_bar_data`）+ Ss 因子（`rb_tv` / `rb_bv`） |
| `demo_list_signals_conf` | `list_signals_conf.py` | 只读校验 `signals.conf` / `symbol_list.conf`（不启动 Ss） |
| `demo_print_market_update_factors` | `print_market_update_factors.py` | 只读浏览 `*.market_update` 因子 |
| `demo_query_dumper_commission` | `query_contract.py` | `query_dumper_t` 手续费查询落盘（mock Td，无 CTP） |
| `demo_query_dumper_position` | `query_position_real.py` | `query_dumper_t` 持仓查询落盘（mock Td） |
| `demo_bridge_marketdata` | — | 纯 tick + `bridge_marketdata_t` + `td_pats`，PnL 统计 |
| `demo_bridge_regression_feed` | — | `bridge::regression_host_t::feed` 手工喂 tick/signal |
| `demo_generate_replay_sample` | `generate_replay_sample.py` | C++ 生成长度前缀 `*.new` 录播小样 |
| `demo_cond_trader` | `xtp_trade.py` / `ustp_trade.py`（CondTrader） | `cond_trader_t` + MdReplayer + TdRander（无 CTP） |
| `demo_model_dumper` | — | tick → Ss → `model_dumper_t` → `*.model_dump` |
| `demo_verify_replay_sample` | `verify_replay_sample.py` / `mddata.py`（`--full` 打印完整 tick） | 只读校验 `*.new` 录播 |
| `demo_pricerx_callback` | `test_pricerx.py` | tick + TdRander → callback_pricer |
| `demo_regression_construct` | — | 加载 conf，构造 `regression_t`（smoke，不 replay） |
| `demo_pricer_order_handler` | — | `order_handler_t` 本地 SUB_SYM + 短回放 + 报单 |
| `demo_strategy_dry_run` | — | 全链路 regression + Td dry-run（只日志、拒单） |
| `demo_td_console_orders` | `td_rand.py` | TdRander + td_console IOC 报单 |
| `demo_amqsvr` | `amqsvr.py`（MdReplayer 演示） | MdReplayer → AmqSvr → RabbitMQ |
| `demo_amqsvr_ctp` | `amqsvr.py`（CTP 模式） | CTP Md → AmqSvr → RabbitMQ |
| `demo_amqmd` | `amqmd.py` | AmqMd → TickDumper → FileSysDb（需 RabbitMQ + `demo_amqsvr` / `demo_amqsvr_ctp` / `amqsvr.py`） |
| `demo_zmqsvr` | `zmqsvr.py`（MdReplayer 演示） | MdReplayer → ZmqSvr → ZMQ pub/svr |
| `demo_zmqsvr_ctp` | `zmqsvr.py`（CTP 模式） | CTP Md → ZmqSvr → ZMQ pub/svr |
| `demo_zmqmd` | `zmqmd.py` | ZmqMd → TickDumper → FileSysDb（需 `demo_zmqsvr` / `demo_zmqsvr_ctp` / `zmqsvr.py`） |
| `demo_xtp_md_dump` | `xtp.py` | **证券** XTP `Md` L5 → `TickDumper`（`PLOUTUS_BUILD_XTP=ON`） |
| `demo_rem_md_dump` | `rem.py` | **期货** REM `Md` L5 五档 → `TickDumper`（证券 L2 深度用 `demo_md_l2_dump` + `remd`；勿用 Td `query_depth`） |
| `demo_rem_td_query` | `query_position_real.py` / `query_contract.py` | **期货+证券** REM `Td` Pos·Instr·Comm（`rem_trade.py` 为报单；`PLOUTUS_REM_TD_EXCHANGE` 区分期货/证券） |
| `demo_ustp_md_dump` | `ustp.py` | **期货** USTP `Md` L5 → `TickDumper` |
| `demo_md_l2_dump` | `md_l2_template.py` / `sipui.py` / `remd.py` 等 | **期货或证券 L2**（`PLOUTUS_MD_L2_VENDOR`；至少一种 L2 适配器编入） |

未提供 C++ 对等示例：CTP 实盘见 `demo_ctp_live`（真实下单，没有只连通的模式）。

## 构建（CMake）

推荐与回测一致的最小配置（等同 `bash scripts/build-replay.sh` 所传的 CMake 选项）：

```bash
cmake -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DPLOUTUS_USE_SYSTEM_LIBS=ON \
  -DPLOUTUS_USE_THIRDPARTY=OFF \
  -DPLOUTUS_BUILD_CPP_EXAMPLES=ON \
  -DPLOUTUS_BUILD_ZMQ=OFF \    # 中间件 demo 需 ON + zeromq-devel
  -DPLOUTUS_BUILD_AMQP=OFF \   # 中间件 demo 需 ON + librabbitmq-devel
  -DPLOUTUS_BUILD_USTP=OFF \
  -DPLOUTUS_BUILD_REM=OFF \
  -DPLOUTUS_BUILD_XTP=OFF \
  -DPLOUTUS_BUILD_SIPUI=OFF \
  -DPLOUTUS_BUILD_REMD=OFF \
  -DPLOUTUS_BUILD_GXMD=OFF \
  -DPLOUTUS_BUILD_GXL2P=OFF \
  -DPLOUTUS_BUILD_USTPL2=OFF \
  -DPLOUTUS_BUILD_DCEL2=OFF

# 全部 demo
cmake --build build --target cpp_demos -j

# 或单个 demo
cmake --build build --target demo_historical_tick_replay -j
cmake --build build --target demo_dump_market_update -j
cmake --build build --target demo_tick_replay_dump -j
cmake --build build --target demo_generate_replay_sample -j
cmake --build build --target demo_cond_trader -j
cmake --build build --target demo_model_dumper -j
cmake --build build --target demo_verify_replay_sample -j
cmake --build build --target demo_pricerx_callback -j
cmake --build build --target demo_td_console_orders -j
cmake --build build --target demo_ctp_live -j          # 需 PLOUTUS_BUILD_CTP=ON 且 CTP SDK
cmake --build build --target demo_ctp_signal_live -j   # 同上：CTP Md → 因子 log
cmake --build build --target demo_amqsvr -j     # 需 PLOUTUS_BUILD_AMQP=ON + librabbitmq
cmake --build build --target demo_amqsvr_ctp -j # 需 PLOUTUS_BUILD_AMQP=ON + PLOUTUS_BUILD_CTP=ON
cmake --build build --target demo_amqmd -j      # 需 PLOUTUS_BUILD_AMQP=ON + librabbitmq
cmake --build build --target demo_zmqsvr -j     # 需 PLOUTUS_BUILD_ZMQ=ON + libzmq
cmake --build build --target demo_zmqsvr_ctp -j # 需 PLOUTUS_BUILD_ZMQ=ON + PLOUTUS_BUILD_CTP=ON
cmake --build build --target demo_zmqmd -j      # 需 PLOUTUS_BUILD_ZMQ=ON + libzmq
cmake --build build --target demo_rem_md_dump demo_rem_td_query -j  # 需 PLOUTUS_BUILD_REM=ON + REM SDK
```

快捷脚本（配置 + 构建 `ploutus`，并因依赖关系一并构建 `cpp_demos`）：

```bash
bash scripts/build-replay.sh
```

**注意**：`build-replay.sh` 默认关闭 `PLOUTUS_BUILD_AMQP` / `PLOUTUS_BUILD_ZMQ`，因此不会生成 `demo_amqmd`、`demo_amqsvr`、`demo_zmqmd` 等中间件 demo（见上表「需 RabbitMQ / ZMQ」条目）。需要时请在上面的 CMake 命令中改为 `ON`，或：

```bash
bash scripts/build-replay.sh -DPLOUTUS_BUILD_AMQP=ON
cmake --build build --target demo_amqmd -j
```

产物目录：**全部 37 个** demo 可执行文件输出至 `build/bin/demo_*`（厂商 `.so` 仍在 `build/ploutus/`；**勿**在 `build/ploutus/` 找 demo 二进制）。

- **24 离线**（`build-replay.sh` 默认）：见 `run-cpp-demos.sh list` → `core`
- **条件编译**（13 个）：`demo_ctp_live` / `demo_ctp_signal_live`；`demo_amqsvr` / `demo_amqmd` / `demo_amqsvr_ctp`；`demo_zmqsvr` / `demo_zmqmd` / `demo_zmqsvr_ctp`；`demo_xtp_md_dump` / `demo_rem_md_dump` / `demo_rem_td_query` / `demo_ustp_md_dump` / `demo_md_l2_dump`

链接：离线 demo（`backtest/`、`tools/` 和 `live/demo_live_trading_system`）链 `ploutus_backtest`（带上 `ploutus_core`）、`protobuf::libprotobuf`、Boost.Filesystem（经 `ploutus_link_boost_filesystem`）；接柜台的 demo 经适配器库链 `ploutus_live`。厂商 demo 经 `ploutus_set_cpp_demo_vendor`：`RUNTIME_OUTPUT_DIRECTORY`=`build/bin/`，RPATH `$ORIGIN/../ploutus`，并对 devtoolset `libstdc++` 加 `-Wl,-rpath-link`（CentOS 7 上厂商预编译 `.so` 需 **GLIBCXX_3.4.21+**，见 `cmake/PloutusCommon.cmake`）。`ploutus_vendor_libs` 将厂商 `.so` 复制到 `build/ploutus/` 并创建 `lib*.so` 符号链接；**从 `build/bin/` 直接运行一般无需 `LD_LIBRARY_PATH`**（`libstdc++` 符号问题可用 `bash scripts/run-ploutus.sh build/bin/demo_*`）。`demo_ctp_live` / `demo_ctp_signal_live` / 中间件 CTP 变体另链 `ctp` + `thost*.so`；AMQP / ZMQ demo 分别链 `amqp_svr` / RabbitMQ、`zmq_svr` / libzmq，其中 `demo_amqsvr` / `demo_zmqsvr` 的行情来自 `md_replayer_t` 回放，另链 `ploutus_backtest`。

## 一键运行

```bash
bash scripts/run-cpp-demos.sh              # 默认 core：24 个离线 demo（无需 CTP / 中间件）
bash scripts/run-cpp-demos.sh backtest     # 快烟：仅 3 个因子 / regression demo
bash scripts/run-cpp-demos.sh list         # 分组与 demo 名
bash scripts/run-cpp-demos.sh middleware   # ZMQ / AMQP 有界冒烟（需对应 demo 已构建）
```

| 分组 | 数量 | 说明 |
|------|------|------|
| `core`（默认） | 24 | 全部 replay-safe demo（`build-replay.sh` 可构建） |
| `backtest` | 3 | `demo_historical_tick_replay`、`demo_market_update_backtest`、`demo_live_trading_system` |
| `replay` | 4 | 生成 / 校验 / 落盘 tick 与 `market_update` |
| `signal` | 6 | Signal Server 与 conf / 因子浏览（录播） |
| `query` | 2 | `query_dumper_t` mock Td |
| `bridge` | 2 | bridge 回测包装 |
| `pricer` | 7 | cond_trader、model_dumper、order_handler、dry-run 等 |
| `middleware` | ≤4 | `demo_amqsvr`+`demo_amqmd`、`demo_zmqsvr`+`demo_zmqmd`（有界 timeout） |
| `ctp` | 0 | 始终跳过：`demo_ctp_live` 只做实盘、会真实下单，脚本从不启动它 |
| `all` | — | `core` + middleware + ctp（缺则 SKIP） |

其余 **13** 个 demo 为 CTP / 中间件 / 厂商 SDK 条件编译目标，见下文各节单独构建与运行。

## Demo — tick 落盘（无策略）

**链路**：`MdReplayer` → `TickDumper` → `FileSysDb`（`replay_dir`）。

```bash
export PLOUTUS_REPLAY_DIR=src/examples/python/replayed_futures
# 默认读 20161111.new（同 replay.py）；合约默认 cu1701
build/bin/demo_tick_replay_dump
```

## Demo — 录制 market_update

**链路**：tick → `Ss(multithread=false)` → `SignalDumper` → `YYYYmmdd.market_update`。

```bash
# 需 rb<交易日>.new（与 symbol_list.conf 中 rb1705 对齐）
./build/bin/demo_generate_replay_sample
# 或 Python：bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py
build/bin/demo_dump_market_update
```

## Demo — 生成录播文件

**链路**：C++ 写入长度前缀 `market_data_t` 帧 → `rb<交易日>.new`（↔ `generate_replay_sample.py`）。

```bash
export PLOUTUS_TRADING_DAY=20161111
./build/bin/demo_generate_replay_sample
./build/bin/demo_verify_replay_sample
```

可选：`PLOUTUS_REPLAY_CONTRACT`（默认 `rb1705`）、`PLOUTUS_REPLAY_NUM_TICKS`、argv `[num_ticks] [output_path]`。

## Demo — 校验录播文件

**链路**：只读解析长度前缀 `market_data_t`（首/末 tick 摘要）。

```bash
build/bin/demo_verify_replay_sample
build/bin/demo_verify_replay_sample src/examples/python/replayed_futures/rb20161111.new
```

## Demo — callback pricer（PricerX）

**链路**：`MdReplayer` + `TdRander` → `callback_pricer_t`（订阅 + 报单回调打印）。

```bash
export PLOUTUS_REPLAY_FILE=src/examples/python/replayed_futures/20161111.new
build/bin/demo_pricerx_callback
```

## Demo — cond_trader 条件单

**链路**：`MdReplayer` + `TdRander` → `cond_trader_t`（默认 mode `bi` 立即报单；`PLOUTUS_COND_MODE=wait` 订阅后按价格触发）。

```bash
export PLOUTUS_TRADING_DAY=20161111
./build/bin/demo_generate_replay_sample   # 若无 rb<day>.new
./build/bin/demo_cond_trader
```

## Demo — model_dumper 模型快照

**链路**：tick → Ss → `model_dumper_t` → `YYYYmmdd.model_dump`（默认读 `src/examples/cpp/fixtures/model_dumper/strategy_info.conf`，该文件不在仓库里；需用 `PLOUTUS_MODEL_DUMPER_STRATEGY_CONF` 指向策略条目含 `symbol` + `model_type` 的 conf）。

```bash
export PLOUTUS_TRADING_DAY=20161111
./build/bin/demo_generate_replay_sample
./build/bin/demo_model_dumper
```

## Demo — AMQP 行情服务端（MdReplayer → RabbitMQ）

**链路**：`MdReplayer`（演示录播 tick；实盘换 CTP `Md`）→ `amqp::md_server_t` → RabbitMQ。

**前置**：RabbitMQ 已启动。合约列表见 `instrs.txt`（客户端 `demo_amqmd` 按同文件订阅）。

**构建**：

```bash
cmake -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DPLOUTUS_USE_SYSTEM_LIBS=ON \
  -DPLOUTUS_BUILD_CPP_EXAMPLES=ON \
  -DPLOUTUS_BUILD_AMQP=ON
cmake --build build --target demo_amqsvr demo_amqmd -j
```

**运行**（仓库根目录；默认 tick `rb<交易日>.new`，可用 `PLOUTUS_REPLAY_FILE` 覆盖）：

```bash
# 终端 1 — 发布端
build/bin/demo_amqsvr

# 终端 2 — 订阅落盘
build/bin/demo_amqmd
```

Python 对照：终端 1 `amqsvr.py`，终端 2 `amqmd.py`。

## Demo — AMQP 行情服务端（CTP Md → RabbitMQ）

**链路**：`ctp::md_exchange_t`（实盘 CTP 行情）→ `amqp::md_server_t` → RabbitMQ。与 `amqsvr.py` CTP 模式一致；录播演示见上一节 `demo_amqsvr`。

**前置**：RabbitMQ 已启动；CTP SDK 在 `src/adapters/ctp/v6.3.15/lib/`；SimNow/券商 Md 账号。合约列表见 `instrs.txt`（客户端 `demo_amqmd` 按同文件订阅）。

**构建**：

```bash
cmake -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DPLOUTUS_USE_SYSTEM_LIBS=ON \
  -DPLOUTUS_BUILD_CPP_EXAMPLES=ON \
  -DPLOUTUS_BUILD_AMQP=ON \
  -DPLOUTUS_BUILD_CTP=ON
cmake --build build --target demo_amqsvr_ctp -j
```

**配置**（勿将真实口令提交 Git）：

1. **JSON**（推荐）：复制 `config/ctp_config.example.json` 为 `config/ctp_config.json`，填入 Md 参数并 `chmod 600`（权限更宽时拒绝读取）后：

```bash
export PLOUTUS_CTP_CONFIG=$PWD/config/ctp_config.json
```

2. **环境变量**（无 JSON 时）：

```bash
export PLOUTUS_CTP_MD_IP=tcp://182.254.243.31:30011
export PLOUTUS_CTP_MD_BROKER=9999
export PLOUTUS_CTP_MD_USER=YOUR_USER
export PLOUTUS_CTP_MD_PASSWORD=YOUR_PASSWORD
```

**运行**（仓库根目录）：

```bash
# CTP 厂商 .so 已在 build/ploutus/（RPATH $ORIGIN/../ploutus），无需 LD_LIBRARY_PATH
# 终端 1 — CTP 发布端
build/bin/demo_amqsvr_ctp
# 终端 2 — 订阅落盘
build/bin/demo_amqmd
```

AMQP 连接：`PLOUTUS_AMQP_HOST`（默认 `localhost`）、`PLOUTUS_AMQP_PORT`（`5672`）、`PLOUTUS_AMQP_USER` / `PLOUTUS_AMQP_PASSWORD`（默认 `guest`）。

客户端单独构建：`cmake --build build --target demo_amqmd -j`。详见 [AMQP.md](../../../docs/AMQP.md)。

## Demo — ZeroMQ 行情服务端（MdReplayer → ZMQ）

**链路**：`MdReplayer`（演示录播 tick；实盘换 CTP `Md`）→ `zmq::md_server_t` → ZMQ pub/svr。

**前置**：地址须与 `zmqaddr.py` 一致（默认 `ipc://zmq_pub`、`ipc://zmq_svr`）。合约列表见 `instrs.txt`（客户端 `demo_zmqmd` 按同文件订阅）。录播 tick 默认 `rb<PLOUTUS_TRADING_DAY>.new`（默认 `rb20161111.new`）；若无该文件，先生成小样或设置 `PLOUTUS_REPLAY_FILE`。

**路径解析**（`demo_common.hpp`）：可从**仓库根目录**或 **`build/bin/`** 直接运行，**不必**强制 `export PLOUTUS_CONFIG_DIR`。相对路径按 cwd → 仓库根（由可执行文件位置推断 `../../`）→ 可执行文件目录依次解析；`instrs.txt` 默认找 `config/instrs.txt`，找不到时回退 **`build/ploutus/instrs.txt`**（若存在）。

**构建**（`build-replay.sh` 默认 `PLOUTUS_BUILD_ZMQ=OFF`，须显式打开）：

```bash
cmake -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DPLOUTUS_USE_SYSTEM_LIBS=ON \
  -DPLOUTUS_BUILD_CPP_EXAMPLES=ON \
  -DPLOUTUS_BUILD_ZMQ=ON
cmake --build build --target demo_zmqsvr demo_zmqmd -j
# 或：cmake --build build --target cpp_demos -j
```

快捷：`bash scripts/build-replay.sh -DPLOUTUS_BUILD_ZMQ=ON && cmake --build build --target demo_zmqsvr demo_zmqmd -j`

**双终端**（须**先**启动发布端，再启动订阅端）：

| 终端 | 角色 | 程序 |
|------|------|------|
| 1 | 发布（MdReplayer → ZMQ bind） | `demo_zmqsvr` |
| 2 | 订阅落盘（ZmqMd → TickDumper） | `demo_zmqmd` |

**落盘目录**（`demo_zmqmd`）：tick 写入 `PLOUTUS_ZMQ_DB/<YYYYMMDD>/`（默认 **`zmq_futures/YYYYMMDD`**）。`demo_zmqmd` 启动时若未设 `PLOUTUS_TRADING_DAY`，会默认为**本地当天日期**（与 Python `zmqmd.py` 行为一致）。

### 环境变量（录播 ZMQ）

| 变量 | 默认 | 说明 |
|------|------|------|
| `PLOUTUS_ZMQ_PUB_ADDR` | `ipc://zmq_pub` | 行情 PUB/SUB（同 `zmqaddr.py`） |
| `PLOUTUS_ZMQ_SVR_ADDR` | `ipc://zmq_svr` | 订阅 PUSH/PULL |
| `PLOUTUS_ZMQ_DB` | `zmq_futures` | 落盘根目录；实际路径 `<db>/<YYYYMMDD>/` |
| `PLOUTUS_ZMQ_CONNECT_DELAY` | `1` | 客户端建连后等待秒数 |
| `PLOUTUS_INSTRS_FILE` | `<config>/instrs.txt` | 订阅合约列表；**须 `export` 或写在命令前** |
| `PLOUTUS_CONFIG_DIR` | `config` | 含 `instrs.txt` 的配置目录（可选；见路径解析） |
| `PLOUTUS_REPLAY_FILE` | `rb<day>.new` | 录播 tick 路径（覆盖默认） |
| `PLOUTUS_REPLAY_PASSES` | `0`（即循环 10000 遍） | `demo_zmqsvr` 录播循环次数 |
| `PLOUTUS_TRADING_DAY` | `20161111`（`demo_zmqsvr`） | `demo_zmqmd` 未设时默认为当天 |
| `PLOUTUS_DUMP_LEVEL` | `1` | L1 snapshot |
| `PLOUTUS_STATUS_INTERVAL` | `60` | 心跳打印间隔（秒） |

### 运行示例

**方式 A — 仓库根目录**：

```bash
# 可选：生成 rb20161111.new（合约须与 instrs.txt 一致）
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py

# 终端 1 — 发布端
build/bin/demo_zmqsvr

# 终端 2 — 订阅落盘 → zmq_futures/<今天>/
build/bin/demo_zmqmd
```

**方式 B — 从 `build/bin/`**（无需设置 `PLOUTUS_CONFIG_DIR`）：

```bash
cd build/bin
# 终端 1
./demo_zmqsvr
# 终端 2（落盘目录相对 cwd：../zmq_futures/ 或 ./zmq_futures/）
./demo_zmqmd
```

自定义合约列表（**必须 export**，否则子进程/另一终端读不到）：

```bash
export PLOUTUS_INSTRS_FILE=config/instrs.txt
build/bin/demo_zmqmd
```

Python 对照：终端 1 `zmqsvr.py`（CTP 模式），录播联调用本 C++ `demo_zmqsvr`；终端 2 `zmqmd.py`。

客户端单独构建：`cmake --build build --target demo_zmqmd -j`。架构细节见 [ZMQ.md](../../../docs/ZMQ.md)。

### 常见错误

| 现象 | 处理 |
|------|------|
| `Missing instrs file` | 确认 `config/instrs.txt` 存在，或 `export PLOUTUS_INSTRS_FILE=...` / `PLOUTUS_CONFIG_DIR=<含 instrs.txt 的目录>`（**不要**设为 `build/ploutus`） |
| `Missing tick replay file` | 运行 `generate_replay_sample.py`，或 `export PLOUTUS_REPLAY_FILE=src/examples/python/replayed_futures/20161111.new` |
| 订阅后无 tick | 先起 `demo_zmqsvr`；核对 `instrs.txt` 合约与录播 tick 中 `contract` 字段一致 |
| 环境变量未生效 | 使用 `export VAR=value` 或 `VAR=value command`；单独一行 `VAR=value` 不会传给后续命令 |

## Demo — ZeroMQ 行情服务端（CTP Md → ZMQ）

**链路**：`ctp::md_exchange_t`（实盘 CTP 行情）→ `zmq::md_server_t` → ZMQ pub/svr。与 `zmqsvr.py` CTP 模式一致；**无 CTP / 无账号**时用上一节 `demo_zmqsvr`（录播）+ `demo_zmqmd` 联调。

**前置**：地址须与 `zmqaddr.py` 一致（默认 `ipc://zmq_pub`、`ipc://zmq_svr`）；CTP SDK 在 `src/adapters/ctp/v6.3.15/lib/`；SimNow/券商 Md 账号。**必须**提供 CTP 配置（见下）；合约列表见 `instrs.txt`（客户端 `demo_zmqmd` 按同文件订阅）。

**路径解析**：与录播 demo 相同，可从仓库根或 `build/bin/` 运行；`instrs.txt` 等相对路径自动按仓库根解析。`PLOUTUS_CONFIG_DIR` 默认仓库根 `config/`，一般不用设；**不要**设为 `build/ploutus`（该目录无示例 conf / `instrs.txt`）。

**构建**（须同时打开 ZMQ 与 CTP）：

```bash
cmake -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DPLOUTUS_USE_SYSTEM_LIBS=ON \
  -DPLOUTUS_BUILD_CPP_EXAMPLES=ON \
  -DPLOUTUS_BUILD_ZMQ=ON \
  -DPLOUTUS_BUILD_CTP=ON
cmake --build build --target demo_zmqsvr_ctp demo_zmqmd -j
```

**CTP 配置**（勿将真实口令提交 Git；**二选一**）：

1. **JSON**（推荐）：复制 [`ctp_config.example.json`](../../../config/ctp_config.example.json)，填入 SimNow/券商 **Md** 参数（`demo_zmqsvr_ctp` 只需 `md_ctp` / `run.md_exchange`，无需 Td）：

```bash
cp config/ctp_config.example.json config/ctp_config.json   # 编辑 user/password
chmod 600 config/ctp_config.json                           # 权限更宽时拒绝读取
export PLOUTUS_CTP_CONFIG=$PWD/config/ctp_config.json
```

2. **环境变量**（无 JSON 时，**须 export**）：

```bash
export PLOUTUS_CTP_MD_IP=tcp://182.254.243.31:30011
export PLOUTUS_CTP_MD_BROKER=9999
export PLOUTUS_CTP_MD_USER=YOUR_USER
export PLOUTUS_CTP_MD_PASSWORD=YOUR_PASSWORD
```

未设置 `PLOUTUS_CTP_CONFIG` 且缺少上述 `PLOUTUS_CTP_MD_*` 时，程序报错 **`CTP Md config error`** 并退出。

**双终端**（须**先**启动 CTP 发布端）：

| 终端 | 角色 | 程序 |
|------|------|------|
| 1 | CTP Md → ZMQ bind | `demo_zmqsvr_ctp` |
| 2 | 订阅落盘 | `demo_zmqmd` |

**落盘目录**：`demo_zmqmd` 写入 **`zmq_futures/<YYYYMMDD>/`**（`PLOUTUS_TRADING_DAY` 或本地当天）。

### 环境变量（CTP + ZMQ）

| 变量 | 默认 | 说明 |
|------|------|------|
| `PLOUTUS_CTP_CONFIG` | — | CTP JSON（推荐；见 `ctp_config.example.json`） |
| `PLOUTUS_CTP_MD_IP` | — | 无 JSON 时的行情 front |
| `PLOUTUS_CTP_MD_BROKER` | — | 经纪公司代码 |
| `PLOUTUS_CTP_MD_USER` / `PLOUTUS_CTP_MD_PASSWORD` | — | 行情账号/密码 |
| `PLOUTUS_CONFIG_DIR` | `config` | 示例 conf 与 `instrs.txt`；**勿用** `build/ploutus` |
| `PLOUTUS_ZMQ_PUB_ADDR` / `SVR_ADDR` | `ipc://zmq_pub` / `ipc://zmq_svr` | 须与对端一致 |
| `PLOUTUS_ZMQ_DB` | `zmq_futures` | 落盘根目录 |
| `PLOUTUS_INSTRS_FILE` | `<config>/instrs.txt` | 须 `export` 或命令前内联 |

### 运行示例

**仓库根目录**：

```bash
export PLOUTUS_CTP_CONFIG=$PWD/my_ctp_md.json   # 或 PLOUTUS_CTP_MD_* 见上
# CTP 厂商 .so 已在 build/ploutus/（RPATH $ORIGIN/../ploutus），无需 LD_LIBRARY_PATH
# 终端 1 — CTP 发布端
build/bin/demo_zmqsvr_ctp
# 终端 2 — 订阅落盘 → zmq_futures/<今天>/
build/bin/demo_zmqmd
```

**从 `build/bin/`**（仍须 export CTP 配置；conf 目录按仓库根解析，不用设 `PLOUTUS_CONFIG_DIR`）：

```bash
export PLOUTUS_CTP_CONFIG=/path/to/my_ctp_md.json
cd build/bin
./demo_zmqsvr_ctp    # 终端 1
./demo_zmqmd         # 终端 2
```

**架构与流程**：双通道 pub/svr、`make_shared<zmq::md_exchange_t>(pub_addr, svr_addr)` 构造/订阅/收包时序见 [ZMQ.md](../../../docs/ZMQ.md)。

### 常见错误

| 现象 | 处理 |
|------|------|
| `CTP Md config error` | 设置 `PLOUTUS_CTP_CONFIG` 或完整 `PLOUTUS_CTP_MD_*`（须 `export`） |
| `Missing instrs file` | 不设 `PLOUTUS_CONFIG_DIR`（默认 `config/`）或指向含 `instrs.txt` 的目录，勿指向 `build/ploutus` |
| 客户端无 tick | 先起 `demo_zmqsvr_ctp`；地址与 `demo_zmqmd` 一致；合约在 CTP 可订阅 |

## Demo — Tcon 控制台报单

**链路**：`TdRander(pass_rate=0.5)` → `td_console_t` 多笔 IOC 开仓（无行情）。

```bash
build/bin/demo_td_console_orders
```

## Demo — regression 构造 smoke（`demo_regression_construct`）

**链路**：加载 conf → `Ts` + `Ss` + `regression_t::new_strategy` → 打印合约/参数/风控；**不** `start()`、**不** replay。

```bash
cmake --build build --target demo_regression_construct -j
build/bin/demo_regression_construct
```

## Demo — order_handler 订阅与报单（`demo_pricer_order_handler`）

**链路**：`MdReplayer` → `Ss` → `order_handler_t`（本地 `SUB_SYM`）→ `Ts` → `TdRander`；短回放后 `gfd_limit_order`。

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py
cmake --build build --target demo_pricer_order_handler -j
PLOUTUS_REPLAY_MAX_TICKS=50 build/bin/demo_pricer_order_handler
```

## Demo — Strategy dry-run（`demo_strategy_dry_run`）

**链路**：与 `demo_historical_tick_replay` 相同 Ss+Ts+`regression_t`，但 Td 为 dry-run（打印 `PLC_ORD` 并 REJECT，无仿真成交）。

```bash
cmake --build build --target demo_strategy_dry_run -j
build/bin/demo_strategy_dry_run
```

## Demo — K 线 + 因子（`demo_bar_factor`）

**链路**：`MdReplayer` → 直连 `SUB_MKT` 用 `update_bar_data()` 聚合 OHLCV 时间 bar；并行 `Ss` 远程 `SUB_SIG` 打印 `signals.conf` 中 `rb_tv_TYPE_5s`、`rb_bv_DIFF_LINEAR_SHIFT_1s`。

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py
cmake --build build --target demo_bar_factor -j
build/bin/demo_bar_factor
```

可选：`PLOUTUS_BAR_SIZE_SEC`（默认 `60`）、`PLOUTUS_BAR_SESSION_START`（默认 `09:00:00`）、`PLOUTUS_PRINT_MAX_ROWS`。

## Demo — 历史 tick 回放（`demo_historical_tick_replay`）

**链路**：`MdReplayer` → `Signal Server`（实时算因子）→ `Trade Server` + `TdRander` → `regression` 策略。

`TdRander` 订阅交易合约的行情（先于 Ss 订阅，同一个 tick 先更新柜台盘口），按买一卖一撮合：穿价单按对手价成交，不穿价的 GFD 挂到行情走到委托价为止，IOC 不穿价撤单。回放每推一个 tick 等 Ts 处理完，策略因这个 tick 发的单在下一个 tick 之前到柜台。`PLOUTUS_TD_PASS_RATE` < 1 时部分单在柜台被随机撤掉。

```bash
export PLOUTUS_REPLAY_DIR=src/examples/python/replayed_futures
build/bin/demo_historical_tick_replay
```

需先有 tick 文件 `rb<交易日>.new`（与 `symbol_list.conf` 中 `rb1705` 一致）：

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py
```

## Demo — 录播/实盘会话 market_update（`demo_market_update_backtest`）

**链路**：读取 `*.market_update`（tick + 已录因子）→ `RegressionFast`；`TdMarket` 用 tick 回放定价。

```bash
# 若无 market_update，先录制：
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/dump_market_update.py
build/bin/demo_market_update_backtest
```

## Demo — 实盘交易系统骨架（`demo_live_trading_system`）

**链路**：`MdReplayer`（演示用，实盘换 `mkt.Md`）→ `Ss(multithread=false)` → `Ts` + `TdRander`/`TdMarket` → `regression` → 持仓与 PnL。

与 `demo_historical_tick_replay` 同一套 Ts+Ss+Strategy，额外打印策略状态、`show_position()`、`show_pnl()`、tick 计数等，便于对照实盘监控。

各组件登记到 `runtime::engine_t`：回放结束先 `ts->wait_idle()` 再打汇总，`main` 返回前 `engine.shutdown()` 按 策略 → Md → Ss → Ts → Td 关停并 join 线程（回放类、CTP 类 demo 同样如此，见 [runtime/README.md](../../core/runtime/README.md)）。

```bash
export PLOUTUS_REPLAY_DIR=src/examples/python/replayed_futures
build/bin/demo_live_trading_system

# 按 tick 价成交（可选）：
export PLOUTUS_TD_SIM=market
export PLOUTUS_SLIPPAGE=0.0
build/bin/demo_live_trading_system
```

策略事件线程和告警文件的开关与 `demo_ctp_live` 相同（`PLOUTUS_STRATEGY_THREAD` / `PLOUTUS_STRATEGY_WAIT` / `PLOUTUS_STRATEGY_CPU`、`PLOUTUS_ALERT_FILE`，见下文 § `demo_ctp_live` 环境变量）。

实盘替换说明见 [BACKTEST.md](../../../docs/BACKTEST.md) §「C++ 实盘骨架 Demo」。

## Demo — REM 行情与 Td 查询

**市场类型**（详见 [ADAPTERS.md](../../../docs/ADAPTERS.md) § REM）：**期货** L5 五档经 `mkt.Md.REM`（`PLOUTUS_REM_MD_EXCHANGE` 或默认期货 venue）；**证券** L2 深度用 `mkt.Md.REMD` → `demo_md_l2_dump`（`PLOUTUS_MD_L2_VENDOR=remd`）。**Td 不支持 `query_depth()`**；Pos·Cap·Comm·Instr·Ord 经 Td，`PLOUTUS_REM_TD_EXCHANGE` 为 `shfe`/`dce`/`zce`/`cffex`（期货）或 `sh`/`sz`（证券）。

**构建**（需 `PLOUTUS_BUILD_REM=ON`，且 `src/adapters/rem/v2.0.3.51/lib/` 下有厂商 SDK）：

```bash
cmake -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DPLOUTUS_USE_SYSTEM_LIBS=ON \
  -DPLOUTUS_BUILD_CPP_EXAMPLES=ON \
  -DPLOUTUS_BUILD_REM=ON
cmake --build build --target demo_rem_md_dump demo_rem_td_query -j
```

### `demo_rem_md_dump` — 期货 Md L5 落盘

**链路**：`rem::md_exchange_t` → `tick_dumper_t` → `FileSysDb`（↔ `rem.py`）。

```bash
export PLOUTUS_REM_MD_IP=tcp://host:port
export PLOUTUS_REM_MD_USER=...
export PLOUTUS_REM_MD_PASSWORD=...
export PLOUTUS_REM_MD_BROKER=              # 可选
export PLOUTUS_REM_MD_EXCHANGE=            # 可选 venue hint（期货）
export PLOUTUS_REM_DB=rem_futures          # 可选，默认 rem_futures
export PLOUTUS_REM_CONNECT_DELAY=1         # 登录后等待秒
build/bin/demo_rem_md_dump
```

### `demo_rem_td_query` — Td Pos·Instr·Comm

**链路**：`rem::td_exchange_t` → `QUE_ORD`（`POSITION` / `INSTR` / `COMMISS`）→ stdout 或 `query_dumper_t` 落盘（↔ `query_position_real.py` / `query_contract.py`；报单见 `rem_trade.py`）。

```bash
export PLOUTUS_REM_TD_IP=tcp://host:port
export PLOUTUS_REM_TD_BROKER=tcp://host:port   # 可选
export PLOUTUS_REM_TD_USER=...
export PLOUTUS_REM_TD_PASSWORD=...
export PLOUTUS_REM_TD_EXCHANGE=shfe            # 期货 shfe/dce/zce/cffex；证券 sh/sz
export PLOUTUS_REM_TD_INVESTOR=...             # 可选，默认同 USER
export PLOUTUS_CONTRACT=cu1712                 # 可选：Instr/Comm 过滤
export PLOUTUS_REM_QUERY_DB=rem_query_out      # 可选：设则 FileSysDb 落盘，不设则 stdout
export PLOUTUS_REM_QUERY_WAIT=5                # 每条查询等待秒
export PLOUTUS_REM_CONNECT_DELAY=3
build/bin/demo_rem_td_query
```

也可用 `bash scripts/run-ploutus.sh build/bin/demo_rem_*` 处理 `libstdc++` 路径。

## Demo — 厂商 Md 落盘（XTP / USTP / L2）

各 demo 均为 **`Md` → `TickDumper` → `FileSysDb`**，凭证经环境变量（无硬编码账号）。市场分类见 [ADAPTERS.md](../../../docs/ADAPTERS.md)。

| Demo | 市场 | CMake | Python 对等 | 主要 env |
|------|------|-------|-------------|----------|
| `demo_xtp_md_dump` | 证券 | `PLOUTUS_BUILD_XTP=ON` | `xtp.py` | `PLOUTUS_XTP_MD_*`、`PLOUTUS_XTP_MD_LOCATION=sh\|sz`、`PLOUTUS_XTP_DB` |
| `demo_ustp_md_dump` | 期货 | `PLOUTUS_BUILD_USTP=ON` | `ustp.py` | `PLOUTUS_USTP_MD_*`、`PLOUTUS_USTP_DB` |
| `demo_md_l2_dump` | 期货/证券 L2 | 至少一种 L2 适配器 ON | `md_l2_template.py` 等 | `PLOUTUS_MD_L2_VENDOR`（`remd`/`sipui`/…）、`PLOUTUS_MD_L2_*`、`PLOUTUS_MD_L2_DB` |

**构建示例**（以 XTP 为例；其余替换 `PLOUTUS_BUILD_*` 与 target 名）：

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release \
  -DPLOUTUS_USE_SYSTEM_LIBS=ON \
  -DPLOUTUS_BUILD_CPP_EXAMPLES=ON \
  -DPLOUTUS_BUILD_XTP=ON
cmake --build build --target demo_xtp_md_dump -j
```

**运行示例**（仓库根目录；各 demo 需 `PLOUTUS_CONFIG_DIR` 下 `instrs.txt` 或 `PLOUTUS_INSTRS_FILE`）：

```bash
export PLOUTUS_XTP_MD_IP=tcp://host:port
export PLOUTUS_XTP_MD_BROKER=1
export PLOUTUS_XTP_MD_USER=...
export PLOUTUS_XTP_MD_PASSWORD=...
export PLOUTUS_XTP_MD_LOCATION=sh
build/bin/demo_xtp_md_dump
```

L2 统一入口：`PLOUTUS_MD_L2_VENDOR=remd`（证券深度）或 `sipui` 等 → `build/bin/demo_md_l2_dump`。

## Demo — CTP 实时行情算因子并写 log（`demo_ctp_signal_live`）

**链路**：`ctp::md_exchange_t`（实盘行情）→ `signal_server_t` → 远程 `SUB_SIG` 单因子 → `PUB_SIG` 追加写入文本 log。  
对照录播版：`demo_signal_single_factor`（`MdReplayer`）。**无 Td / 策略 / 报单**。

**构建**（同 `demo_ctp_live`，需 CTP SDK）：

```bash
cmake --build build --target demo_ctp_signal_live -j
```

**运行**：

```bash
export PLOUTUS_CTP_CONFIG=$PWD/my_ctp.json   # 或 PLOUTUS_CTP_MD_*
export PLOUTUS_SIGNAL_NAME=rb_tv_TYPE_5s     # signals.conf 键名
export PLOUTUS_SIGNAL_LOG=./signal_live.log  # 输出文件（默认 signal_live.log）
export PLOUTUS_RUN_SECONDS=300               # 默认 300；0 表示直到 Ctrl+C

bash scripts/run-ploutus.sh build/bin/demo_ctp_signal_live
# log 列：row\tvalue\tcontract\ttime（前 N 行同时打 stdout，见 PLOUTUS_PRINT_MAX_ROWS）
```

| 变量 | 默认 | 说明 |
|------|------|------|
| `PLOUTUS_SIGNAL_NAME` | `rb_tv_TYPE_5s` | 单条因子名 |
| `PLOUTUS_SIGNAL_LOG` | `signal_live.log` | 信号文本 log（append） |
| `PLOUTUS_RUN_SECONDS` | `300` | >0 到时退出；`0` 常驻 |
| `PLOUTUS_PRINT_MAX_ROWS` | `20` | stdout 额外打印上限 |

确保 `signals.conf` / `symbol_list.conf` 中的品种与当前交易日主力合约匹配（SimNow 需改成当日可订合约）。

## Demo — CTP 实盘（`demo_ctp_live`）

**目的**：完整实盘管线——**CTP 行情 → 因子计算 → 信号 → 策略 → CTP 报单**，单进程直连柜台，订单真实发出。实现见 [`live/demo_ctp_live.cpp`](live/demo_ctp_live.cpp)、[`demo_ctp_config.hpp`](demo_ctp_config.hpp)。

**警告**：连的是**真实 CTP**（SimNow 或生产），务必先用仿真账户；本入口强制关掉 dry-run（`PLOUTUS_DEMO_DRY_RUN` 被覆盖为 0）。建议设 `PLOUTUS_RUN_SECONDS` 限制运行时长。退出时不撤单、不平仓。

**构建**（需 `PLOUTUS_BUILD_CTP=ON`，且 `src/adapters/ctp/v6.3.15/lib/` 下有厂商 SDK）：

```bash
cmake -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DPLOUTUS_USE_SYSTEM_LIBS=ON \
  -DPLOUTUS_BUILD_CPP_EXAMPLES=ON \
  -DPLOUTUS_BUILD_CTP=ON
cmake --build build --target demo_ctp_live -j
```

**固定路径**（写死在代码里，部署时不用 export 配置路径）：

| 内容 | 路径 |
|------|------|
| 柜台账号文件 | `/shared/ctp_config.json`（权限 600，格式见 [CONFIG.md § ctp_config.json](../../../docs/CONFIG.md#ctp_configjson)） |
| 策略 / 因子 / 风控配置 | `/shared/`：`signals.conf`、`symbol_list.conf`、`strategy_info.conf`、`risk.conf`，多账户时还有各账户的风控文件 |
| 日志 | `/shared/log/trade_YYYYMMDDHHMM.log` |
| 订单流水 | `journal/orders_<账户>_<交易日>.log`（`PLOUTUS_ORDER_JOURNAL_DIR` 可改目录）；交易日取 CTP 登录给的，夜盘属于下一个交易日，换交易日重新登录时换新文件 |
| CTP 交易流文件 | `ctp_flow/td_<经纪商>_<账户>/`（账号文件 td 条目的 `flow_path` 可改），每个账户一个目录 |

```bash
build/bin/demo_ctp_live
# 或处理 libstdc++ 路径：bash scripts/run-ploutus.sh build/bin/demo_ctp_live
```

### 单账户与多账户

- **单账户**（账号文件的 `run` 里只有 `td_exchange`）：一个 Td + 一个 Ts，跑 `PLOUTUS_STRATEGY`（默认 `regression.smoke`）一个策略，风控用全局 `risk.conf`。
- **多账户**（`run.accounts`，模板见 [`config/ctp_config.multi.example.json`](../../../config/ctp_config.multi.example.json)）：每个账户一套 Td + Ts + 订单流水，行情 Md 和信号 Ss 共用；每个账户写自己跑哪些策略（`strategies`）和风控文件（`risk_conf`，相对路径相对 `/shared/`），策略只往自己账户的 Ts 下单。启动时先检查各账户的风控文件能读、是 JSON 对象，有错直接退出。
- 账号文件里账户之间冲突（同一 td 条目、同一经纪商 + 账户、同一流文件目录、共用风控文件、同一策略写在两个账户下），或多账户时有账户缺 `strategies` / `risk_conf`，启动时报错退出。
- 自成交检查和账户级风控（限额、报撤单笔数、当日亏损熔断）都是**按账户**算的，不跨账户合并。

### 架构

```mermaid
flowchart LR
  CTP_MD[ctp::md_exchange_t]
  SS[signal_server_t]
  subgraph A[账户 A]
    STRAT_A[regression_t × N]
    TS_A[trade_server_t]
    TD_A[ctp::td_exchange_t]
  end
  subgraph B[账户 B]
    STRAT_B[regression_t × M]
    TS_B[trade_server_t]
    TD_B[ctp::td_exchange_t]
  end
  CTP_MD --> SS
  SS --> STRAT_A
  SS --> STRAT_B
  STRAT_A --> TS_A --> TD_A
  STRAT_B --> TS_B --> TD_B
  TD_A -.回报.-> TS_A
  TD_B -.回报.-> TS_B
```

单账户时只有一组。每个 `regression_t` 有自己的事件线程（`PLOUTUS_STRATEGY_THREAD`），Ss 的行情 / 因子和 Ts 的回报都排进同一个队列，按到达顺序处理；每个 Ts 是该账户唯一改账户状态的线程。分层和线程见 [docs/ARCHITECTURE.md](../../../docs/ARCHITECTURE.md)。

### 代码 walkthrough

| 步骤 | 代码块 | 作用 |
|------|--------|------|
| 1 | `init_live_logging()` | 日志写到 `/shared/log/` |
| 2 | `load_ctp_config_from_json("/shared/ctp_config.json")` | 读 Md 和各账户的 Td 参数（**无硬编码口令**），检查账户之间不冲突 |
| 3 | `load_backtest_configs()` | 加载 `signals.conf`、`symbol_list.conf`、`strategy_info.conf`、`risk.conf` |
| 4 | `resolve_risk_conf()` | 多账户时先检查各账户的风控文件 |
| 5 | `md_exchange_t(...)` + `signal_server_t::new_signal_server(md, false)` | 共用的行情和因子 |
| 6 | 每个账户：`make_ctp_td()` → `trade_server_t::new_trade_server(_with_config)` → `open_daily_journal()` → `init_query()` | Td、Ts（多账户时风控来自 `risk_config_t::from_file`）、订单流水（等 Td 登录拿到 CTP 交易日，最多 `PLOUTUS_TD_LOGIN_WAIT` 秒，等不到退出）、启动查询 |
| 7 | 每个策略：`regression_t::new_strategy(name, CTP 交易日, ts, ss)` | 绑定到所属账户的 Ts |
| 8 | `start()` + 主循环 | CTP 异步回调驱动；全部策略停下或 `PLOUTUS_RUN_SECONDS` 到时 `stop()` |
| 9 | 各 Ts `wait_idle()` → `engine.shutdown()` | 处理完在途命令后按 策略 → Md → Ss → Ts → Td 关停 |
| 10 | `show_status` / `show_position` / `show_pnl` | 每个策略打印状态、持仓与 PnL 明细 |

**策略与 pricer**：单账户默认 `PLOUTUS_STRATEGY=regression.smoke`，对应 `strategy_info.conf` 中：

```json
"regression.smoke": {
    "pricer_type": "NEXT_TICK_MR",
    "trade_symbol": "rb",
    "size": 1,
    "signals": {
        "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
        "rb_tv_TYPE_5s": 0.3
    }
}
```

因子定义在 `signals.conf`；合约映射在 `symbol_list.conf`（示例 `rb` → `rb1705`）。实盘时请按当前主力合约修改 `symbol_list.conf` 与 CTP 订阅。同一套策略参数要跑两个账户时，在 `strategy_info.conf` 里复制一份换个名字。

### 预期输出

```
--- account td_account_a ---
risk conf      : /shared/risk_account_a.conf
order journal  : journal/orders_<账户>_<交易日>.log (CTP trading day <交易日>)
flow path      : ctp_flow/td_<经纪商>_<账户>/
strategy       : <策略名> (trade contract rb1705)
...
--- run (strat.start; CTP callbacks drive the loop) ---
...
--- status (60s) ---
[td_account_a] <策略名>
strategy ticks : 1234
total pnl      : 0.00
```

每次状态输出和退出前还按账户打印账户状态视图（`trade_server_t::account_state()`：Td 连接、交易开关、在途单数、各合约持仓、保证金、对账是否有异常），见 [TRADE_SERVER.md § 账户状态视图](../../../docs/TRADE_SERVER.md#账户状态视图)。

退出时每个策略打印 `show_status()` / `show_position()` / `show_pnl()` 明细。

### `demo_ctp_live` 环境变量

配置路径固定（见上表），只保留运行参数：

| 变量 | 默认 | 说明 |
|------|------|------|
| `PLOUTUS_STRATEGY` | `regression.smoke` | 单账户、没写 `strategies` 时跑的策略 |
| `PLOUTUS_TRADING_DAY` | 当天 | 不再决定流水文件名和策略的交易日（都用 CTP 登录给的）；手工设了而和 CTP 不一致时打一行提示 |
| `PLOUTUS_TD_LOGIN_WAIT` | `60` | 开订单流水前等 Td 登录拿交易日的秒数 |
| `PLOUTUS_RUN_SECONDS` | `0` | >0 时到时 `stop()` 全部策略 |
| `PLOUTUS_STATUS_INTERVAL` | `60` | 周期性打印各策略 tick 数 / PnL / 信号 |
| `PLOUTUS_ORDER_JOURNAL_DIR` | `journal` | 订单流水目录 |
| `PLOUTUS_STRATEGY_THREAD` | `1` | 每个策略一个事件线程（Strategy Engine）；`0` 不开，行情 / 回报在 Ss / Ts 线程上直接处理 |
| `PLOUTUS_STRATEGY_WAIT` | `blocking` | 事件线程空闲时怎么等：`blocking` / `phased` / `yielding` / `busy_spin`（后两个空闲也占满一个核） |
| `PLOUTUS_STRATEGY_CPU` | 不绑 | 第一个策略事件线程绑的核，后面的策略依次加 1（跨账户编号） |
| `PLOUTUS_ALERT_FILE` | 不写 | 告警另外按行追加到这个 JSONL 文件，给外部监控 `tail`；告警总会写日志。见 [monitor/README.md](../../core/monitor/README.md) |

## 环境变量

| 变量 | 默认 |
|------|------|
| `PLOUTUS_CONFIG_DIR` | `config` |
| `PLOUTUS_REPLAY_DIR` | `src/examples/python/replayed_futures`（与 conf 目录无关） |
| `PLOUTUS_STRATEGY` | `regression.smoke` |
| `PLOUTUS_TRADING_DAY` | `20161111` |
| `PLOUTUS_REPLAY_FILE` | tick 路径（`demo_tick_replay_dump` / `demo_pricerx` 默认 `…/20161111.new`；因子 demo 默认 `rb<day>.new`） |
| `PLOUTUS_SIGNAL_NAME` | `rb_tv_TYPE_5s`（`demo_signal_single_factor` / `demo_ctp_signal_live`） |
| `PLOUTUS_SIGNAL_LOG` | `signal_live.log`（`demo_ctp_signal_live`：PUB_SIG 文本 log） |
| `PLOUTUS_BAR_SIZE_SEC` | `60`（`demo_bar_factor`：时间 bar 宽度，秒） |
| `PLOUTUS_BAR_SESSION_START` | `09:00:00`（`demo_bar_factor`：`update_bar_data` 会话起点） |
| `PLOUTUS_PRINT_MAX_ROWS` | `15`–`30`（`demo_signal_*`：stdout 行数上限） |
| `PLOUTUS_DUMP_CONTRACT` | `cu1701`（TickDumper / PricerX） |
| `PLOUTUS_SESSION_START` / `PLOUTUS_SESSION_END` | `09:00:00` / `15:00:00`（SignalDumper） |
| `PLOUTUS_ORDER_CONTRACT` / `PLOUTUS_ORDER_LOOPS` | `cu1612` / `6`（td_console demo） |
| `PLOUTUS_REPLAY_MAX_TICKS` | `50`（`demo_pricer_order_handler`：回放 tick 上限） |
| `PLOUTUS_TD_PASS_RATE` | `1.0`（`demo_historical_tick_replay` / `demo_live_trading_system` / `demo_pricer_order_handler`，`TdRander` 成交率） |
| `PLOUTUS_TD_SIM` | `rander`（`demo_live_trading_system`：`rander` 或 `market`） |
| `PLOUTUS_SLIPPAGE` | `0.0`（`demo_market_update_backtest` / `demo_live_trading_system` `TdMarket` 滑点，单位 tick） |
| `PLOUTUS_CTP_CONFIG` | —（CTP JSON；见 `ctp_config.example.json`；`demo_ctp_live` 不用它，固定读 `/shared/ctp_config.json`） |
| `PLOUTUS_CTP_MD_*` / `PLOUTUS_CTP_TD_*` | —（无 JSON 时的 front/经纪/用户/密码） |
| `PLOUTUS_CTP_APPID` / `PLOUTUS_CTP_AUTHCODE` | —（CTP 穿透认证） |
| `PLOUTUS_CTP_TD_FLOW_PATH` | —（无 JSON 时 CTP 交易流文件目录；空 = `ctp_flow/td_<经纪商>_<账户>/`） |
| `PLOUTUS_RUN_SECONDS` | `0`（`demo_ctp_live`：>0 时到时 `stop()`；中间件 demo 见各节） |
| `PLOUTUS_STATUS_INTERVAL` | `60`（`demo_ctp_live` / 中间件 demo） |
| `PLOUTUS_STRATEGY_THREAD` / `PLOUTUS_STRATEGY_WAIT` / `PLOUTUS_STRATEGY_CPU` | `1` / `blocking` / 不绑（`demo_ctp_live` / `demo_live_trading_system`：策略事件线程） |
| `PLOUTUS_ALERT_FILE` | 不写（`demo_ctp_live` / `demo_live_trading_system`：告警 JSONL 文件） |
| `PLOUTUS_INSTRS_FILE` | `<config>/instrs.txt`（`demo_amqsvr` / `demo_amqsvr_ctp` / `demo_amqmd` / `demo_zmqsvr` / `demo_zmqsvr_ctp` / `demo_zmqmd`） |
| `PLOUTUS_REPLAY_PASSES` | `0`（服务端 demo：默认循环 tick 文件 10000 次） |
| `PLOUTUS_AMQP_HOST` / `PORT` / `USER` / `PASSWORD` | `localhost` / `5672` / `guest` / `guest` |
| `PLOUTUS_AMQP_DB` | `amq_futures` |
| `PLOUTUS_ZMQ_PUB_ADDR` / `SVR_ADDR` | `ipc://zmq_pub` / `ipc://zmq_svr`（同 `zmqaddr.py`） |
| `PLOUTUS_ZMQ_DB` | `zmq_futures`（落盘至 `<db>/<YYYYMMDD>/`；`demo_zmqmd` 未设 `PLOUTUS_TRADING_DAY` 时用本地当天） |
| `PLOUTUS_ZMQ_CONNECT_DELAY` | `1`（连接后等待秒，同 `zmqmd.py` 的 `sleep(1)`） |
| `PLOUTUS_REM_MD_*` / `PLOUTUS_REM_TD_*` | —（REM 行情 / 交易；见 § REM 行情与 Td 查询） |
| `PLOUTUS_REM_MD_EXCHANGE` | —（`demo_rem_md_dump` 可选 venue hint） |
| `PLOUTUS_REM_DB` | `rem_futures`（`demo_rem_md_dump` 落盘根目录） |
| `PLOUTUS_REM_QUERY_DB` | —（`demo_rem_td_query`：设则 FileSysDb 落盘，不设则 stdout） |
| `PLOUTUS_REM_QUERY_WAIT` | `5`（`demo_rem_td_query`：每条 QUE_ORD 后等待秒） |
| `PLOUTUS_REM_CONNECT_DELAY` | `1`（Md）/ `3`（Td） |
| `PLOUTUS_XTP_MD_*` / `PLOUTUS_XTP_DB` / `PLOUTUS_XTP_CONNECT_DELAY` | —（`demo_xtp_md_dump`；见 § 厂商 Md 落盘） |
| `PLOUTUS_USTP_MD_*` / `PLOUTUS_USTP_DB` / `PLOUTUS_USTP_CONNECT_DELAY` | —（`demo_ustp_md_dump`） |
| `PLOUTUS_MD_L2_VENDOR` / `PLOUTUS_MD_L2_*` / `PLOUTUS_MD_L2_DB` | `remd`（`demo_md_l2_dump`；vendor=`sipui`/`remd`/…） |

## 相关文档

- [docs/README.md](../../../docs/README.md) — `docs/` 分类索引
- [ADAPTERS.md](../../../docs/ADAPTERS.md) — 10 个适配器的能力矩阵、Python `type` 速查
- [signal/README.md](../../core/signal/README.md) — Signal Server 七步示例与 `SUB_SIG`
- [algorithm/README.md](../../core/signal/algorithm/README.md) — 12 种因子 `var` 算法
- [BACKTEST.md](../../../docs/BACKTEST.md) — 带因子回测路径 A/B
- [CI_REPLAY.md](../../../docs/CI_REPLAY.md) — 录播冒烟
- [pricer/strategy/README.md](../../core/pricer/strategy/README.md) — C++ `regression_t` 与 demo 中的 Strategy 管线
- [src/examples/README.md](../README.md) — Python 脚本索引与覆盖度
- [scripts/README.md](../../../scripts/README.md) — `build-replay.sh`、`run-cpp-demos.sh`
- 根目录 [README.md](../../../README.md) — `cpp_demos`、CMake 选项
