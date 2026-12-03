# C++ 回测 / 实盘骨架 Demo

共 **39** 个可执行 `demo_*`（CMake `cpp_demos`；部分需对应 SDK / 中间件才编入），在仓库根目录运行。

`build-replay.sh` 默认构建 **25** 个离线 demo（`core` 分组；无 AMQP / ZMQ / 厂商 SDK）；CTP 另需 `PLOUTUS_BUILD_CTP=ON` 且 SDK 在树内；中间件类另需 `PLOUTUS_BUILD_AMQP` / `PLOUTUS_BUILD_ZMQ`；厂商 Md/Td 见各 `PLOUTUS_BUILD_*=ON`。

## Python ↔ C++ 对照

| C++ 可执行文件 | Python 脚本 | 管线概要 |
|----------------|---------------|----------|
| `demo_historical_tick_replay` | `run_factor_replay.py` | tick → Ss → Ts → regression |
| `demo_market_update_backtest` | `run_factor_backtest.py` | `*.market_update` → RegressionFast |
| `demo_live_trading_system` | `trade_server.py` | tick → Ss → Ts → regression（监控输出） |
| `demo_ctp_live` | `test_ctp.py` / 实盘 | 统一 CTP 实盘 demo：`--connect`（仅 Md/Td）、`--strategy`、`--full`（见下文） |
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
| `demo_bridge_regression_feed` | — | `bridge::regression_t::feed` 手工喂 tick/signal |
| `demo_generate_replay_sample` | `generate_replay_sample.py` | C++ 生成长度前缀 `*.new` 录播小样 |
| `demo_cond_trader` | `xtp_trade.py` / `ustp_trade.py`（CondTrader） | `cond_trader_t` + MdReplayer + TdRander（无 CTP） |
| `demo_model_dumper` | — | tick → Ss → `model_dumper_t` → `*.model_dump` |
| `demo_verify_replay_sample` | `verify_replay_sample.py` / `mddata.py`（`--full` 打印完整 tick） | 只读校验 `*.new` 录播 |
| `demo_pricerx_callback` | `test_pricerx.py` | tick + TdRander → callback_pricer |
| `demo_regression_construct` | — | 加载 conf，构造 `regression_t`（smoke，不 replay） |
| `demo_pricer_order_handler` | — | `order_handler_t` 本地 SUB_SYM + 短回放 + 报单 |
| `demo_place_order` | — | `test_place_order_t` 订阅行情 + 周期性 IOC 报单（录播 smoke） |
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
| `demo_oes_md_dump` | `oes.py` | **证券 L2** OES `Md` → `TickDumper`（统一 L2 亦可用 `demo_md_l2_dump` + `oes`） |
| `demo_dfitc_md_dump` | `dfitc.py` | **期货** DFITC XSPEED L1 → `TickDumper`（L2 用 `demo_md_l2_dump` + `dfitc_l2`） |
| `demo_md_l2_dump` | `md_l2_template.py` / `sipui.py` / `remd.py` 等 | **期货或证券 L2**（`PLOUTUS_MD_L2_VENDOR`；至少一种 L2 适配器编入） |

未提供 C++ 对等示例：CTP 连通见 `demo_ctp_live --connect`；DFITC X1 Td 报单无专用 demo。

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
  -DPLOUTUS_BUILD_DFITC=OFF \
  -DPLOUTUS_BUILD_REM=OFF \
  -DPLOUTUS_BUILD_XTP=OFF \
  -DPLOUTUS_BUILD_OES=OFF \
  -DPLOUTUS_BUILD_OESCAP=OFF \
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

产物目录：**全部 39 个** demo 可执行文件输出至 `build/bin/demo_*`（厂商 `.so` 仍在 `build/ploutus/`；**勿**在 `build/ploutus/` 找 demo 二进制）。

- **25 离线**（`build-replay.sh` 默认）：`demo_historical_tick_replay` … `demo_place_order`（见 `run-cpp-demos.sh list` → `core`）
- **条件编译**（15 个）：`demo_ctp_live` / `demo_ctp_signal_live`；`demo_amqsvr` / `demo_amqmd` / `demo_amqsvr_ctp`；`demo_zmqsvr` / `demo_zmqmd` / `demo_zmqsvr_ctp`；`demo_xtp_md_dump` / `demo_rem_md_dump` / `demo_rem_td_query` / `demo_ustp_md_dump` / `demo_oes_md_dump` / `demo_dfitc_md_dump` / `demo_md_l2_dump`

链接：`ploutus_core`、`protobuf::libprotobuf`、Boost.Filesystem（经 `ploutus_link_boost_filesystem`）。厂商 demo 经 `ploutus_set_cpp_demo_vendor`：`RUNTIME_OUTPUT_DIRECTORY`=`build/bin/`，RPATH `$ORIGIN/../ploutus`，并对 devtoolset `libstdc++` 加 `-Wl,-rpath-link`（CentOS 7 上厂商预编译 `.so` 需 **GLIBCXX_3.4.21+**，见 `cmake/PloutusCommon.cmake`）。`ploutus_vendor_libs` 将厂商 `.so` 复制到 `build/ploutus/` 并创建 `lib*.so` 符号链接；**从 `build/bin/` 直接运行一般无需 `LD_LIBRARY_PATH`**（`libstdc++` 符号问题可用 `bash scripts/run-ploutus.sh build/bin/demo_*`）。DFITC 类 demo 额外链接 `-ldl`；X1 Td 相关 `.so` 另链 `-luuid`（`ploutus_link_vendor_so`）。`demo_ctp_live` / `demo_ctp_signal_live` / 中间件 CTP 变体另链 `ctp` + `thost*.so`；AMQP / ZMQ demo 分别链 `amqp_svr` / RabbitMQ、`zmq_svr` / libzmq。

## 一键运行

```bash
bash scripts/run-cpp-demos.sh              # 默认 core：25 个离线 demo（无需 CTP / 中间件）
bash scripts/run-cpp-demos.sh backtest     # 快烟：仅 3 个因子 / regression demo
bash scripts/run-cpp-demos.sh list         # 分组与 demo 名
bash scripts/run-cpp-demos.sh middleware   # ZMQ / AMQP 有界冒烟（需对应 demo 已构建）
```

| 分组 | 数量 | 说明 |
|------|------|------|
| `core`（默认） | 25 | 全部 replay-safe demo（`build-replay.sh` 可构建） |
| `backtest` | 3 | `demo_historical_tick_replay`、`demo_market_update_backtest`、`demo_live_trading_system` |
| `replay` | 4 | 生成 / 校验 / 落盘 tick 与 `market_update` |
| `signal` | 6 | Signal Server 与 conf / 因子浏览（录播） |
| `query` | 2 | `query_dumper_t` mock Td |
| `bridge` | 2 | bridge 回测包装 |
| `pricer` | 8 | cond_trader、order_handler、place_order、dry-run 等 |
| `middleware` | ≤4 | `demo_amqsvr`+`demo_amqmd`、`demo_zmqsvr`+`demo_zmqmd`（有界 timeout） |
| `ctp` | 1 | `demo_ctp_live --strategy` + `PLOUTUS_DEMO_DRY_RUN=1`（需 CTP 配置） |
| `all` | — | `core` + middleware + ctp（缺则 SKIP） |

其余 **15** 个 demo 为 CTP / 中间件 / 厂商 SDK 条件编译目标，见下文各节单独构建与运行。

## Demo — tick 落盘（无策略）

**链路**：`MdReplayer` → `TickDumper` → `FileSysDb`（`replay_dir`）。

```bash
export PLOUTUS_CONFIG_DIR=src/examples/python
export PLOUTUS_REPLAY_DIR=src/examples/python/replayed_futures
# 默认读 20161111.new（同 replay.py）；合约默认 cu1701
build/bin/demo_tick_replay_dump
```

## Demo — 录制 market_update

**链路**：tick → `Ss(multithread=false)` → `SignalDumper` → `YYYYmmdd.market_update`。

```bash
# 需 rb<交易日>.new（与 symbol_list.conf 中 rb1705 对齐）
./build/bin/demo_generate_replay_sample
# 或 Python：bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py
build/bin/demo_dump_market_update
```

## Demo — 生成录播文件

**链路**：C++ 写入长度前缀 `market_data_t` 帧 → `rb<交易日>.new`（↔ `generate_replay_sample.py`）。

```bash
export PLOUTUS_CONFIG_DIR=src/examples/python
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
export PLOUTUS_CONFIG_DIR=src/examples/python
export PLOUTUS_TRADING_DAY=20161111
./build/bin/demo_generate_replay_sample   # 若无 rb<day>.new
./build/bin/demo_cond_trader
```

## Demo — model_dumper 模型快照

**链路**：tick → Ss → `model_dumper_t` → `YYYYmmdd.model_dump`（默认用 `fixtures/model_dumper/strategy_info.conf` 单模型 conf）。

```bash
export PLOUTUS_CONFIG_DIR=src/examples/python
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

1. **JSON**（推荐）：复制 `config/ctp_config.example.json`，填入 Md 参数后：

```bash
export PLOUTUS_CTP_CONFIG=/path/to/your_ctp_config.json
export PLOUTUS_CONFIG_DIR=src/examples/python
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
export PLOUTUS_CONFIG_DIR=src/examples/python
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

**路径解析**（`demo_common.hpp`）：可从**仓库根目录**或 **`build/bin/`** 直接运行，**不必**强制 `export PLOUTUS_CONFIG_DIR`。相对路径按 cwd → 仓库根（由可执行文件位置推断 `../../`）→ 可执行文件目录依次解析；`instrs.txt` 默认找 `src/examples/python/instrs.txt`，找不到时回退 **`build/ploutus/instrs.txt`**（若存在）。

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
| `PLOUTUS_CONFIG_DIR` | `src/examples/python` | 含 `instrs.txt` 的配置目录（可选；见路径解析） |
| `PLOUTUS_REPLAY_FILE` | `rb<day>.new` | 录播 tick 路径（覆盖默认） |
| `PLOUTUS_REPLAY_PASSES` | `0`（即循环 10000 遍） | `demo_zmqsvr` 录播循环次数 |
| `PLOUTUS_TRADING_DAY` | `20161111`（`demo_zmqsvr`） | `demo_zmqmd` 未设时默认为当天 |
| `PLOUTUS_DUMP_LEVEL` | `1` | L1 snapshot |
| `PLOUTUS_STATUS_INTERVAL` | `60` | 心跳打印间隔（秒） |

### 运行示例

**方式 A — 仓库根目录**：

```bash
# 可选：生成 rb20161111.new（合约须与 instrs.txt 一致）
bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py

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
export PLOUTUS_INSTRS_FILE=src/examples/python/instrs.txt
build/bin/demo_zmqmd
```

Python 对照：终端 1 `zmqsvr.py`（CTP 模式），录播联调用本 C++ `demo_zmqsvr`；终端 2 `zmqmd.py`。

客户端单独构建：`cmake --build build --target demo_zmqmd -j`。架构细节见 [ZMQ.md](../../../docs/ZMQ.md)。

### 常见错误

| 现象 | 处理 |
|------|------|
| `Missing instrs file` | 确认 `src/examples/python/instrs.txt` 存在，或 `export PLOUTUS_INSTRS_FILE=...` / `PLOUTUS_CONFIG_DIR=src/examples/python`（**不要**设为 `build/ploutus`） |
| `Missing tick replay file` | 运行 `generate_replay_sample.py`，或 `export PLOUTUS_REPLAY_FILE=src/examples/python/replayed_futures/20161111.new` |
| 订阅后无 tick | 先起 `demo_zmqsvr`；核对 `instrs.txt` 合约与录播 tick 中 `contract` 字段一致 |
| 环境变量未生效 | 使用 `export VAR=value` 或 `VAR=value command`；单独一行 `VAR=value` 不会传给后续命令 |

## Demo — ZeroMQ 行情服务端（CTP Md → ZMQ）

**链路**：`ctp::md_exchange_t`（实盘 CTP 行情）→ `zmq::md_server_t` → ZMQ pub/svr。与 `zmqsvr.py` CTP 模式一致；**无 CTP / 无账号**时用上一节 `demo_zmqsvr`（录播）+ `demo_zmqmd` 联调。

**前置**：地址须与 `zmqaddr.py` 一致（默认 `ipc://zmq_pub`、`ipc://zmq_svr`）；CTP SDK 在 `src/adapters/ctp/v6.3.15/lib/`；SimNow/券商 Md 账号。**必须**提供 CTP 配置（见下）；合约列表见 `instrs.txt`（客户端 `demo_zmqmd` 按同文件订阅）。

**路径解析**：与录播 demo 相同，可从仓库根或 `build/bin/` 运行；`instrs.txt` 等相对路径自动按仓库根解析。**`PLOUTUS_CONFIG_DIR` 须指向 `src/examples/python`**（或绝对路径如 `/root/mintrade-main/src/examples/python`），**不要**设为 `build/ploutus`（该目录无示例 conf / `instrs.txt`）。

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

1. **JSON**（推荐）：复制 [`ctp_config.example.json`](ctp_config.example.json)，填入 SimNow/券商 **Md** 参数（`demo_zmqsvr_ctp` 只需 `md_ctp` / `run.md_exchange`，无需 Td）：

```bash
cp config/ctp_config.example.json /path/to/my_ctp_md.json   # 编辑 user/password
export PLOUTUS_CTP_CONFIG=/path/to/my_ctp_md.json
export PLOUTUS_CONFIG_DIR=src/examples/python
# 或绝对路径：export PLOUTUS_CONFIG_DIR=/root/mintrade-main/src/examples/python
```

2. **环境变量**（无 JSON 时，**须 export**）：

```bash
export PLOUTUS_CTP_MD_IP=tcp://182.254.243.31:30011
export PLOUTUS_CTP_MD_BROKER=9999
export PLOUTUS_CTP_MD_USER=YOUR_USER
export PLOUTUS_CTP_MD_PASSWORD=YOUR_PASSWORD
export PLOUTUS_CONFIG_DIR=src/examples/python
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
| `PLOUTUS_CONFIG_DIR` | `src/examples/python` | 示例 conf 与 `instrs.txt`；**勿用** `build/ploutus` |
| `PLOUTUS_ZMQ_PUB_ADDR` / `SVR_ADDR` | `ipc://zmq_pub` / `ipc://zmq_svr` | 须与对端一致 |
| `PLOUTUS_ZMQ_DB` | `zmq_futures` | 落盘根目录 |
| `PLOUTUS_INSTRS_FILE` | `<config>/instrs.txt` | 须 `export` 或命令前内联 |

### 运行示例

**仓库根目录**：

```bash
export PLOUTUS_CONFIG_DIR=src/examples/python
export PLOUTUS_CTP_CONFIG=$PWD/my_ctp_md.json   # 或 PLOUTUS_CTP_MD_* 见上
# CTP 厂商 .so 已在 build/ploutus/（RPATH $ORIGIN/../ploutus），无需 LD_LIBRARY_PATH
# 终端 1 — CTP 发布端
build/bin/demo_zmqsvr_ctp
# 终端 2 — 订阅落盘 → zmq_futures/<今天>/
build/bin/demo_zmqmd
```

**从 `build/bin/`**（仍须 export CTP 与 `PLOUTUS_CONFIG_DIR`；路径解析不替代 CTP 凭证）：

```bash
export PLOUTUS_CONFIG_DIR=/root/mintrade-main/src/examples/python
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
| `Missing instrs file` | `PLOUTUS_CONFIG_DIR=src/examples/python`，勿指向 `build/ploutus` |
| 客户端无 tick | 先起 `demo_zmqsvr_ctp`；地址与 `demo_zmqmd` 一致；合约在 CTP 可订阅 |

## Demo — Tcon 控制台报单

**链路**：`TdRander(pass_rate=0.5)` → `td_console_t` 多笔 IOC 开仓（无行情）。

```bash
build/bin/demo_td_console_orders
```

## Demo — regression 构造 smoke（`demo_regression_construct`）

**链路**：加载 conf → `Ts` + `Ss` + `regression_t::new_strategy` → 打印合约/参数/风控；**不** `start()`、**不** replay。

```bash
export PLOUTUS_CONFIG_DIR=src/examples/python
cmake --build build --target demo_regression_construct -j
build/bin/demo_regression_construct
```

## Demo — order_handler 订阅与报单（`demo_pricer_order_handler`）

**链路**：`MdReplayer` → `Ss` → `order_handler_t`（本地 `SUB_SYM`）→ `Ts` → `TdRander`；短回放后 `gfd_limit_order`。

```bash
export PLOUTUS_CONFIG_DIR=src/examples/python
bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py
cmake --build build --target demo_pricer_order_handler -j
PLOUTUS_REPLAY_MAX_TICKS=50 build/bin/demo_pricer_order_handler
```

## Demo — place_order 冒烟探针（`demo_place_order`）

**链路**：`MdReplayer` → `Ss` → `test_place_order_t` → `Ts` → `TdRander`；每 10 个 tick 在合约 min 价发 IOC 买单。

```bash
export PLOUTUS_CONFIG_DIR=src/examples/python
bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py
cmake --build build --target demo_place_order -j
PLOUTUS_REPLAY_MAX_TICKS=100 build/bin/demo_place_order
```

## Demo — Strategy dry-run（`demo_strategy_dry_run`）

**链路**：与 `demo_historical_tick_replay` 相同 Ss+Ts+`regression_t`，但 Td 为 dry-run（打印 `PLC_ORD` 并 REJECT，无仿真成交）。

```bash
export PLOUTUS_CONFIG_DIR=src/examples/python
cmake --build build --target demo_strategy_dry_run -j
build/bin/demo_strategy_dry_run
```

## Demo — K 线 + 因子（`demo_bar_factor`）

**链路**：`MdReplayer` → 直连 `SUB_MKT` 用 `update_bar_data()` 聚合 OHLCV 时间 bar；并行 `Ss` 远程 `SUB_SIG` 打印 `signals.conf` 中 `rb_tv_TYPE_5s`、`rb_bv_DIFF_LINEAR_SHIFT_1s`。

```bash
export PLOUTUS_CONFIG_DIR=src/examples/python
bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py
cmake --build build --target demo_bar_factor -j
build/bin/demo_bar_factor
```

可选：`PLOUTUS_BAR_SIZE_SEC`（默认 `60`）、`PLOUTUS_BAR_SESSION_START`（默认 `09:00:00`）、`PLOUTUS_PRINT_MAX_ROWS`。

## Demo — 历史 tick 回放（`demo_historical_tick_replay`）

**链路**：`MdReplayer` → `Signal Server`（实时算因子）→ `Trade Server` + `TdRander` → `regression` 策略。

```bash
export PLOUTUS_CONFIG_DIR=src/examples/python
export PLOUTUS_REPLAY_DIR=src/examples/python/replayed_futures
build/bin/demo_historical_tick_replay
```

需先有 tick 文件 `rb<交易日>.new`（与 `symbol_list.conf` 中 `rb1705` 一致）：

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py
```

## Demo — 录播/实盘会话 market_update（`demo_market_update_backtest`）

**链路**：读取 `*.market_update`（tick + 已录因子）→ `RegressionFast`；`TdMarket` 用 tick 回放定价。

```bash
# 若无 market_update，先录制：
bash scripts/run-ploutus.sh python2 src/examples/python/dump_market_update.py
build/bin/demo_market_update_backtest
```

## Demo — 实盘交易系统骨架（`demo_live_trading_system`）

**链路**：`MdReplayer`（演示用，实盘换 `mkt.Md`）→ `Ss(multithread=false)` → `Ts` + `TdRander`/`TdMarket` → `regression` → 持仓与 PnL。

与 `demo_historical_tick_replay` 同一套 Ts+Ss+Strategy，额外打印策略状态、`show_position()`、`show_pnl()`、tick 计数等，便于对照实盘监控。

```bash
export PLOUTUS_CONFIG_DIR=src/examples/python
export PLOUTUS_REPLAY_DIR=src/examples/python/replayed_futures
build/bin/demo_live_trading_system

# 按 tick 价成交（可选）：
export PLOUTUS_TD_SIM=market
export PLOUTUS_SLIPPAGE=0.0
build/bin/demo_live_trading_system
```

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
export PLOUTUS_CONFIG_DIR=src/examples/python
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

## Demo — 厂商 Md 落盘（XTP / USTP / OES / DFITC / L2）

各 demo 均为 **`Md` → `TickDumper` → `FileSysDb`**，凭证经环境变量（无硬编码账号）。市场分类见 [ADAPTERS.md](../../../docs/ADAPTERS.md)。

| Demo | 市场 | CMake | Python 对等 | 主要 env |
|------|------|-------|-------------|----------|
| `demo_xtp_md_dump` | 证券 | `PLOUTUS_BUILD_XTP=ON` | `xtp.py` | `PLOUTUS_XTP_MD_*`、`PLOUTUS_XTP_MD_LOCATION=sh\|sz`、`PLOUTUS_XTP_DB` |
| `demo_ustp_md_dump` | 期货 | `PLOUTUS_BUILD_USTP=ON` | `ustp.py` | `PLOUTUS_USTP_MD_*`、`PLOUTUS_USTP_DB` |
| `demo_oes_md_dump` | 证券 L2 | `PLOUTUS_BUILD_OES=ON` | `oes.py` | `PLOUTUS_OES_MD_*`、`PLOUTUS_OES_DB` |
| `demo_dfitc_md_dump` | 期货 L1 | `PLOUTUS_BUILD_DFITC=ON` | `dfitc.py` | `PLOUTUS_DFITC_MD_*`、`PLOUTUS_DFITC_DB` |
| `demo_md_l2_dump` | 期货/证券 L2 | 至少一种 L2 适配器 ON | `md_l2_template.py` 等 | `PLOUTUS_MD_L2_VENDOR`（`remd`/`oes`/`sipui`/`dfitc_l2`/…）、`PLOUTUS_MD_L2_*`、`PLOUTUS_MD_L2_DB` |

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
export PLOUTUS_CONFIG_DIR=src/examples/python
export PLOUTUS_XTP_MD_IP=tcp://host:port
export PLOUTUS_XTP_MD_BROKER=1
export PLOUTUS_XTP_MD_USER=...
export PLOUTUS_XTP_MD_PASSWORD=...
export PLOUTUS_XTP_MD_LOCATION=sh
build/bin/demo_xtp_md_dump
```

L2 统一入口：`PLOUTUS_MD_L2_VENDOR=remd`（证券深度）或 `oes` / `sipui` / `dfitc_l2` 等 → `build/bin/demo_md_l2_dump`。DFITC X1 Td 报单无专用 C++ demo。

## Demo — CTP 实时行情算因子并写 log（`demo_ctp_signal_live`）

**链路**：`ctp::md_exchange_t`（实盘行情）→ `signal_server_t` → 远程 `SUB_SIG` 单因子 → `PUB_SIG` 追加写入文本 log。  
对照录播版：`demo_signal_single_factor`（`MdReplayer`）。**无 Td / 策略 / 报单**。

**构建**（同 `demo_ctp_live`，需 CTP SDK）：

```bash
cmake --build build --target demo_ctp_signal_live -j
```

**运行**：

```bash
export PLOUTUS_CONFIG_DIR=src/examples/python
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

原 `demo_live_ctp`、`demo_live_ctp_strategy`、`demo_ctp_full_pipeline` 已合并为**单一可执行文件**，通过 CLI 或 `PLOUTUS_CTP_MODE` 选择层级：

| 模式 | CLI / env | 作用 |
|------|-----------|------|
| **connect** | `--connect`（默认） | CTP Md+Td 登录、合约订阅（`SUB_MKT`）、可选持仓/资金查询；**无** Signal Server / regression |
| **strategy** | `--strategy` | Md → Ss → `regression_t` → Ts → Td；支持 `PLOUTUS_DEMO_DRY_RUN=1` |
| **full** | `--full` | 与 strategy 相同管线，额外打印中文全链路警告与说明（原 full_pipeline 文档向） |

**构建**（需 `PLOUTUS_BUILD_CTP=ON`，且 `src/adapters/ctp/v6.3.15/lib/` 下有厂商 SDK）：

```bash
cmake -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DPLOUTUS_USE_SYSTEM_LIBS=ON \
  -DPLOUTUS_BUILD_CPP_EXAMPLES=ON \
  -DPLOUTUS_BUILD_CTP=ON
cmake --build build --target demo_ctp_live -j
```

**配置**（勿将真实口令提交 Git）：复制 `config/ctp_config.example.json` 填入 SimNow/券商参数，或设置 `PLOUTUS_CTP_MD_*` / `PLOUTUS_CTP_TD_*`（见 `demo_ctp_config.hpp`）。

**运行示例**：

```bash
export PLOUTUS_CONFIG_DIR=src/examples/python
export PLOUTUS_CTP_CONFIG=$PWD/my_ctp.json   # 勿提交真实口令到 Git

# 1) 仅验证 Md/Td 连通（默认 300s，每 30s 打印 tick 计数）
build/bin/demo_ctp_live --connect

# 2) 策略骨架（首次建议 dry-run）
export PLOUTUS_DEMO_DRY_RUN=1
export PLOUTUS_RUN_SECONDS=300
build/bin/demo_ctp_live --strategy

# 3) 全链路说明模式（与 --strategy 相同逻辑）
build/bin/demo_ctp_live --full
```

也可用 `bash scripts/run-ploutus.sh build/bin/demo_ctp_live --connect` 处理 `libstdc++` 路径。

### strategy / full 管线说明

**目的**：演示完整实盘管线——**CTP 行情 → 因子计算 → 信号 → 小策略 → CTP 报单**，单进程直连 SimNow/券商柜台。实现见 `demo_ctp_common.hpp` + `demo_ctp_live.cpp`。

**警告**：

- 默认连接**真实 CTP**（SimNow 或生产）。务必使用**仿真账户**，勿将生产口令写入 Git。
- **首次联调**请设 `PLOUTUS_DEMO_DRY_RUN=1`（只收行情、打印报单、不登录交易 front）。
- 建议设 `PLOUTUS_RUN_SECONDS` 限制运行时长。

### 架构

```
  ┌─────────────────┐     tick 回调      ┌──────────────────┐
  │ ctp::md_exchange│ ─────────────────► │ signal_server_t  │
  │     _t (CTP Md) │                    │  (signals.conf)  │
  └─────────────────┘                    └────────┬─────────┘
                                                  │ 因子更新
                                                  ▼
  ┌─────────────────┐     报单/撤单        ┌──────────────────┐
  │ ctp::td_exchange│ ◄───────────────── │  trade_server_t  │
  │     _t (CTP Td) │                    │      (OMS)       │
  └────────┬────────┘                    └────────▲─────────┘
           │ 成交回报                              │
           └──────────────────────────────────────┤
                                                  │
                                         ┌────────┴─────────┐
                                         │   regression_t   │
                                         │ (strategy_info)  │
                                         └──────────────────┘
```

dry-run 模式下 `ctp::td_exchange_t` 替换为进程内 `td_dry_run_t`：打印 `PLC_ORD` 并返回 `REJECT`，策略不会挂起等待成交。

Mermaid 版本：

```mermaid
flowchart LR
  CTP_MD[ctp::md_exchange_t]
  SS[signal_server_t]
  TS[trade_server_t]
  CTP_TD[ctp::td_exchange_t]
  STRAT[regression_t]
  CTP_MD --> SS
  SS --> STRAT
  STRAT --> TS
  TS --> CTP_TD
  CTP_MD -.行情回调.-> SS
  CTP_TD -.回报.-> TS
```

### 代码 walkthrough（`demo_ctp_live` strategy/full）

| 步骤 | 代码块 | 作用 |
|------|--------|------|
| 1 | `init_logging()` + `print_banner()` | 初始化日志，打印策略名 / 交易日 / 配置目录 |
| 2 | `print_live_trading_warning()` | 打印实盘风险警告；dry-run 时提示只收行情 |
| 3 | `load_ctp_config()` | 从 `PLOUTUS_CTP_CONFIG` JSON 或 `PLOUTUS_CTP_MD_*` / `PLOUTUS_CTP_TD_*` 读取 Md/Td 连接参数（**无硬编码口令**） |
| 4 | `load_backtest_configs()` | 加载 `signals.conf`、`symbol_list.conf`、`strategy_info.conf`、`risk.conf` |
| 5 | `md_exchange_t(...)` | 连接 CTP 行情 front，订阅 `symbol_list.conf` 中合约，tick 经回调送入 Ss |
| 6 | `make_ctp_td()` 或 `td_dry_run_t` | 真实 CTP 交易 front，或 dry-run 模拟拒单 |
| 7 | `signal_server_t::new_signal_server(md, false)` | 按 `signals.conf` 实时算因子；`multithread=false` 与录播 demo 一致，避免竞态 |
| 8 | `trade_server_t::new_trade_server(td)` | 订单路由：策略 `PLC_ORD` → Td → 柜台 |
| 9 | `regression_t::new_strategy(...)` | 默认 `regression.smoke`，`pricer_type=NEXT_TICK_MR`（见 `strategy_info.conf`） |
| 10 | `strat->start()` + 主循环 `sleep` | CTP 异步回调驱动；`PLOUTUS_RUN_SECONDS` 超时调用 `stop()` |
| 11 | `show_status` / `show_position` / `show_pnl` | 退出前打印策略状态、持仓与 PnL 明细 |

**策略与 pricer**：默认 `PLOUTUS_STRATEGY=regression.smoke`，对应 `strategy_info.conf` 中：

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

因子定义在 `signals.conf`；合约映射在 `symbol_list.conf`（示例 `rb` → `rb1705`）。实盘时请按当前主力合约修改 `symbol_list.conf` 与 CTP 订阅。

### 配置文件

| 文件 | 路径 | 说明 |
|------|------|------|
| CTP 连接 | `PLOUTUS_CTP_CONFIG` | 复制 `ctp_config.example.json` 并填入 SimNow/券商 Md+Td |
| `signals.conf` | `$PLOUTUS_CONFIG_DIR/signals.conf` | 因子定义（如 `rb_bv_DIFF_LINEAR_SHIFT_1s`） |
| `strategy_info.conf` | `.../strategy_info.conf` | 策略参数、`pricer_type`、信号权重 |
| `symbol_list.conf` | `.../symbol_list.conf` | 品种 → 合约、ticksize、乘数 |
| `risk.conf` | `.../risk.conf` | 保证金与 max_size 风控 |

SimNow 与生产：JSON 中 front 地址不同（SimNow 见 `ctp_config.example.json` 注释地址）；生产环境需券商提供的 Md/Td front、穿透 `appid`/`authcode`。

### 预期输出

启动后大致可见：

```
=== C++ demo: CTP 全链路实盘（Md → Ss → Strategy → Ts → Td） ===
strategy     : regression.smoke
...
╔══════════════════════════════════════════════════════════════╗
║  警告：本程序连接 CTP 柜台，策略可能自动报单与成交。          ║
...
--- pipeline ---
1. CTP Md (md_exchange_t)     : 接收实盘 tick
2. Signal Server (Ss)         : signals.conf 定义因子，tick 驱动更新
...
--- run (strat.start; CTP callbacks drive the loop) ---
[INFO] [Strategy regression.smoke] subscribe market data rb1705 successfully
...
--- status (60s) ---
strategy ticks : 1234
total pnl      : 0.00
pos_signal     : ...
```

dry-run 下若策略触发报单，会出现 `[dry-run] PLC_ORD contract=rb1705 ...`。退出时打印 `show_position()` / `show_pnl()` 明细。

### `demo_ctp_live` 环境变量

| 变量 | 默认 | 说明 |
|------|------|------|
| `PLOUTUS_CONFIG_DIR` | `src/examples/python` | 策略与因子 conf 目录 |
| `PLOUTUS_STRATEGY` | `regression.smoke` | `strategy_info.conf` 中的策略名 |
| `PLOUTUS_TRADING_DAY` | `20161111` | 传给 `regression_t::new_strategy` |
| `PLOUTUS_CTP_CONFIG` | — | CTP JSON（Md/Td） |
| `PLOUTUS_CTP_MD_*` / `PLOUTUS_CTP_TD_*` | — | 无 JSON 时的 front/经纪/用户/密码 |
| `PLOUTUS_CTP_APPID` / `PLOUTUS_CTP_AUTHCODE` | — | 穿透认证（SimNow 见 example JSON） |
| `PLOUTUS_DEMO_DRY_RUN` | — | `1`：不连 CTP Td，订单只打印 |
| `PLOUTUS_RUN_SECONDS` | `0` | >0 时到时 `strat.stop()` |
| `PLOUTUS_STATUS_INTERVAL` | `60` | 周期性打印 tick 数 / PnL / 信号 |

## 环境变量

| 变量 | 默认 |
|------|------|
| `PLOUTUS_CONFIG_DIR` | `src/examples/python` |
| `PLOUTUS_REPLAY_DIR` | `<config>/replayed_futures` |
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
| `PLOUTUS_CTP_MODE` | `connect`（`connect` / `strategy` / `full`；与 CLI 二选一） |
| `PLOUTUS_CTP_CONFIG` | —（CTP JSON；见 `ctp_config.example.json`） |
| `PLOUTUS_CTP_MD_*` / `PLOUTUS_CTP_TD_*` | —（无 JSON 时的 front/经纪/用户/密码） |
| `PLOUTUS_CTP_APPID` / `PLOUTUS_CTP_AUTHCODE` | —（CTP 穿透认证） |
| `PLOUTUS_SUB_CONTRACT` | —（`--connect`：单合约订阅；默认 `instrs.txt` 或 `PLOUTUS_DUMP_CONTRACT`） |
| `PLOUTUS_CONNECT_QUERY_DELAY` | `5`（`--connect`：登录后多少秒查询持仓/资金） |
| `PLOUTUS_CONNECT_SKIP_QUERY` | —（`--connect`：`1` 跳过 Td 查询） |
| `PLOUTUS_RUN_SECONDS` | `300`（connect）/ `0`（strategy：>0 时 `strat.stop()`） |
| `PLOUTUS_STATUS_INTERVAL` | `30`（connect）/ `60`（strategy / 中间件 demo） |
| `PLOUTUS_DEMO_DRY_RUN` | —（strategy/full：`1` 时只收行情、日志拒单，不连 Td） |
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
| `PLOUTUS_OES_MD_*` / `PLOUTUS_OES_DB` / `PLOUTUS_OES_CONNECT_DELAY` | —（`demo_oes_md_dump`；Python 同前缀） |
| `PLOUTUS_DFITC_MD_*` / `PLOUTUS_DFITC_DB` / `PLOUTUS_DFITC_CONNECT_DELAY` | —（`demo_dfitc_md_dump` XSPEED L1） |
| `PLOUTUS_MD_L2_VENDOR` / `PLOUTUS_MD_L2_*` / `PLOUTUS_MD_L2_DB` | `remd`（`demo_md_l2_dump`；vendor=`oes`/`sipui`/`remd`/`dfitc_l2`/…） |

## 相关文档

- [docs/README.md](../../../docs/README.md) — `docs/` 分类索引
- [ADAPTERS.md](../../../docs/ADAPTERS.md) — 13 适配器能力矩阵、Python `type` 速查
- [signal/README.md](../../core/signal/README.md) — Signal Server 七步示例与 `SUB_SIG`
- [algorithm/README.md](../../core/signal/algorithm/README.md) — 12 种因子 `var` 算法
- [BACKTEST.md](../../../docs/BACKTEST.md) — 带因子回测路径 A/B
- [CI_REPLAY.md](../../../docs/CI_REPLAY.md) — 录播冒烟
- [pricer/strategy/README.md](../../core/pricer/strategy/README.md) — C++ `regression_t` 与 demo 中的 Strategy 管线
- [src/examples/README.md](../README.md) — Python 脚本索引与覆盖度
- [scripts/README.md](../../../scripts/README.md) — `build-replay.sh`、`run-cpp-demos.sh`
- 根目录 [README.md](../../../README.md) — `cpp_demos`、CMake 选项
