# 单元测试说明（`ploutus_ut`）

> **本文件是单元测试的权威说明**（`build-ut`、`ploutus_ut`、Catch2 标签、目录布局、regression/bridge fixture）。根 [README.md](../README.md) 与 [scripts/README.md](../scripts/README.md) 仅保留摘要；构建命令见 scripts/README。

Catch2 v1.x（默认 pin **1.12.2**）单元测试，可执行目标 **`ut`**，CTest 注册名 **`ploutus_ut`**（标签 `unit`）。Catch2 语法与入门教程见 [docs/CATCH2.md](../docs/CATCH2.md)。

---

## 快速开始

### 1. 获取 Catch2 头文件

```bash
bash thirdparty/fetch-vendor.sh --catch-only
```

### 2. 独立构建树 `build-ut/`（与 CI 一致，推荐）

```bash
rm -rf build-ut && mkdir -p build-ut && cd build-ut
cmake .. \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=../cmake/toolchains/centos7-devtoolset-10.cmake \
  -DPLOUTUS_USE_SYSTEM_LIBS=ON \
  -DPLOUTUS_BUILD_TESTS=ON
cmake --build . --target ut -j"$(nproc)"
ctest --output-on-failure -R ploutus_ut
```

可执行文件路径：`build-ut/ploutus/ut`（`WORKING_DIRECTORY` 与 CTest 相同）。

也可在主 `build/` 树追加 `-DPLOUTUS_BUILD_TESTS=ON`：

```bash
bash scripts/build-centos7.sh -DPLOUTUS_BUILD_TESTS=ON
cd build && ctest --output-on-failure -R ploutus_ut
```

### 3. 按 Catch2 标签过滤（在 `build-ut/ploutus/` 下）

```bash
./ut "[regression]"          # 8：策略 regression_t（4）+ bridge regression_t（4）
./ut "[bridge]"              # 4：bridge::regression_t
./ut "[trade_server]"        # trade_server_t（mkt.Ts）
./ut "[smoke]"               # regression + bridge + delay_test 冒烟子集
./ut "[delay_test]"          # delay_test_t 延迟探针冒烟（2 例）
./ut "[regression][risk]"    # Ts 零 max_size 拒单链
./ut "[adapter][ctp]"         # CTP 深度 tick 映射（需 CTP SDK 已编入）
./ut "[adapter][rem]"         # REM EES tick 映射（需 REM SDK 已编入）
./ut "[amqp][middleware]"    # 需 cmake 时 PLOUTUS_BUILD_AMQP=ON
```

列出全部用例：`./ut --list-tests`；列出标签：`./ut --list-tags`。

---

## 目录结构与职责

源码按**模块分子目录**（非扁平堆在 `tests/` 根下）：

| 目录 | 源文件（`CMakeLists.txt`） | 职责 |
|------|---------------------------|------|
| *(根)* | `main.cpp` | Catch2 入口 |
| *(根)* | `config_fake.h`、`fakeit.hpp` | 内存注入 `conf_t`；FakeIt（GCC/Clang） |
| `time/` | `time_test.cpp`、`clock_range_test.cpp` | 交易日历、`clock_range_t` |
| `core/` | `closure_test.cpp`、`lf_test.cpp`、`self_check_test.cpp`、`logger_test.cpp` | 闭包、无锁队列、自成交检查、`logger_t` 文件 sink |
| `trade/` | `td_test.cpp`、`trade_server_test.cpp`、`position_manager_test.cpp`、`self_trader_test.cpp`、`td_fake.*` | TD 抽象、`trade_server_t`、持仓、自成交 |
| `md/` | `md_test.cpp`、`md_fake.*` | 行情适配与 fake |
| `signal/` | `ss_test.cpp`、`bv_test.cpp` | Signal Server、BV 因子 |
| `strategy/` | `order_handler_test.cpp`、`losswin_handler_test.cpp`、`position_monitor_test.cpp`、`regression_smoke_test.cpp`、`delay_test_smoke_test.cpp`、`regression_fixture.h`、`td_fake.*` | 策略执行层、`regression_t` / `delay_test_t` 冒烟 |
| `bridge/` | `bridge_regression_smoke_test.cpp` | `bridge::regression_t` 回测包装 |
| `utils/` | `*_parser_test.cpp` | `symbol` / `signal` / `strategy` / `risk` JSON 解析 |
| `middleware/` | `amqp/*`、`zmq/*`（条件编入） | 仅当对应 `amqp_svr` / `zmq_svr` 目标存在时链接 |
| `fix/` | `market_data_request_test.cpp` | FIX `market_data/*` 头 accessor 冒烟（`[fix][market_data]`） |
| `adapters/` | `ctp_md_mapping_test.cpp`、`rem_md_mapping_test.cpp`（条件编入） | CTP/REM 录播 tick → `market_data_t` 映射 smoke |

中间件用例：**configure 时** `PLOUTUS_BUILD_ZMQ=ON` / `PLOUTUS_BUILD_AMQP=ON` 才会编入 `ut`（CI 默认开启，见下节）。

---

## Catch2 标签一览

| 标签 | 典型文件 | 说明 |
|------|----------|------|
| `[regression]` `[smoke]` | `strategy/regression_smoke_test.cpp` | 策略层 `regression_t` |
| `[delay_test]` `[smoke]` | `strategy/delay_test_smoke_test.cpp` | 联调工具 `delay_test_t` |
| `[regression][risk]` | 同上 | `init_conf_zero_risk` + Ts 拒单 |
| `[bridge]` `[regression]` | `bridge/bridge_regression_smoke_test.cpp` | 回测 bridge 包装 |
| `[trade_server]` | `trade/trade_server_test.cpp` | `trade_server_t` |
| `[td]` `[md]` `[ss]` | `trade/`、`md/`、`signal/` | 柜台与行情、Ss |
| `[order_handler]` `[losswin]` | `strategy/` | 订单与止盈止损 |
| `[logger]` | `core/logger_test.cpp` | `logger_t` 文件 sink |
| `[strategy_parser]` 等 | `utils/` | 配置解析 |
| `[zmq][middleware]` `[amqp][middleware]` | `middleware/` | 条件编译 |
| `[fix][market_data]` | `fix/market_data_request_test.cpp` | FIX 行情消息头 |
| `[adapter][ctp][smoke]` `[adapter][rem][smoke]` | `adapters/*_md_mapping_test.cpp` | 适配器 tick 映射（需对应 SDK 已编入） |
| `[hide][perf]` | `time/`、`utils/` | 性能用例，默认可跳过 |

---

## regression / bridge 专节

两套 **`regression_t` 不是同一个类**：

- **`ploutus::pricer::strategy::regression_t`** — 实盘/因子链路策略核心（`regression_smoke_test.cpp`）
- **`ploutus::bridge::regression_t`** — 回测薄包装（`feed` / `get_pnl` / `spit`）

### 共享 fixture

| 文件 | 作用 |
|------|------|
| [`config_fake.h`](config_fake.h) | `fake::config_t::init_conf()`：注入 `risk` / `symbol` / `signal` / `strategy`（含 **`regression.smoke`**）；`init_conf_zero_risk()` 将 `max_size` / `max_net_size` 置 0，供 Ts 风控拒单测试 |
| [`strategy/regression_fixture.h`](strategy/regression_fixture.h) | `regression_ss_fake_t`（模拟 Ss 订阅 ACK、`set_signal` / `update_md`）；`session_exchange_ns`、`fill_native_md` / `fill_pb_md` |
| [`strategy/td_fake.*`](strategy/td_fake.h) | 策略测试用假 TD，队列 `dequeue(place_order_t)` |

策略冒烟辅助函数（`regression_smoke_test.cpp`）：`drive_take_tick` 先 `PUB_SIG` 再 `PUB_MKT`（**md 时间戳须晚于 signal**，以便 `update_cmpl_signal` 复制组合信号），触发 `NEXT_TICK_MR` 下单路径。

### `strategy/regression_smoke_test.cpp`（10 例）

| 用例 | 标签 | 验证要点 |
|------|------|----------|
| `regression_t smoke construct` | `[regression][smoke]` | `new_strategy("regression.smoke", …)`；合约 `rb1705`；初始 PnL≈0、未 stop |
| `regression_t symbol params from conf` | `[regression][smoke]` | `symbol_parser` ticksize/multiplier/contract 与 fake conf 一致 |
| `regression_t start and strong signal can place order` | `[regression][smoke]` | `start()` + 强信号 tick → `fake_td_t` 收到 `place_order`，`volume > 0` |
| `regression_t stop cancels pending GFD for NEXT_TICK_MR` | `[regression][stop]` | `stop()` 后 fake TD 收到撤单 |
| `regression_t stop skips cancel for BAR_INTERVAL` | `[regression][stop]` | `stop()` 后 **无** 撤单 |
| `regression_t stop skips cancel for NEXT_TICK_TOP` | `[regression][stop]` | 同 BAR，`NEXT_TICK_TOP` 不撤 pending GFD |
| `regression_t SAME_TICK_TAKER …`（3 例） | `[regression][same_tick]` | 同 tick 下单 / md 晚于 signal 不下 / FILLED 回报 |
| `regression_t trade_server zero max_size rejects order` | `[regression][risk]` | `init_conf_zero_risk()` + `trade_server_t` → 驱动 tick 后 **无** 下单入队 |

```bash
cd build-ut/ploutus && ./ut "[regression]"
```

### `bridge/bridge_regression_smoke_test.cpp`（4 例）

| 用例 | 标签 | 验证要点 |
|------|------|----------|
| `bridge regression_t smoke construct` | `[bridge][regression][smoke]` | 构造、`pnl`、`is_stop`、`spit()` 初始为空 |
| `bridge regression_t feed tick and signal without crash` | `[bridge][regression][smoke]` | 序列化 `PUB_MKT` / `PUB_SIG` `feed`，不崩溃 |
| `bridge regression_t ord sts feed` | `[bridge][regression][smoke]` | `ORD_STS`（FILLED）`feed` |
| `bridge regression_t strong signal may emit place order` | `[bridge][regression]` | 强信号 + 双 tick `feed`；`spit()` 解析 `place_order_t`（`rb1705`、`volume>0`、`price≈bid`） |

```bash
cd build-ut/ploutus && ./ut "[bridge]"
```

### `strategy/delay_test_smoke_test.cpp`（2 例）

| 用例 | 标签 | 验证要点 |
|------|------|----------|
| `delay_test_t smoke construct` | `[delay_test][smoke]` | `new_delay_tester` + `subscribe_symbol` → Ss 回 `ACK_MKT`，不崩溃 |
| `delay_test_t pub mkt places ioc order` | `[delay_test][smoke]` | `PUB_MKT` 驱动 IOC 卖单（`volume=-1`、`contract=rb1705`、`price=last+10*ticksize`）；`total_ticks_` 耗尽后再 tick 触发 `stop_test`，无二次下单 |

```bash
cd build-ut/ploutus && ./ut "[delay_test]"
```

---

## `trade_server_test.cpp`（5 例）

针对 [`trade_server_t`](../src/core/trade/trade_server_t.cpp)（Python `mkt.Ts`），配合 `config_fake.h`、`trade/td_fake` 与文件内 `recording_td_t`：

| 用例 | 验证 |
|------|------|
| `trade_server place order maps td id to strategy id` | 下单：策略侧 `local_id` 与 TD 侧分离；成交回传仍用策略 id |
| `trade_server cancel remaps strategy local id to td local id` | 撤单：策略 id → TD `local_id` remapping |
| `trade_server rejects order before forwarding to td` | 超 `max_size` → `EXCEED_MAX_POS`，**不**转发 TD |
| `trade_server forwards query to td` | `QUE_ORD` 转发至 TD，保留 query receptor |
| `trade_server ignores duplicate position and capital query results` | 重复 `POS_STS` / `CUSCAP_STS` 可安全忽略 |

```bash
cd build-ut/ploutus && ./ut "[trade_server]"
```

---

## CI 对齐

[`.github/workflows/ci.yml`](../.github/workflows/ci.yml) 在 **Build and run unit tests** 步骤中：

1. `bash thirdparty/fetch-vendor.sh --catch-only`
2. 清空并创建 `build-ut/`
3. `cmake`：`Release`、CentOS7 devtoolset-10、`PLOUTUS_USE_SYSTEM_LIBS=ON`、`PLOUTUS_BUILD_ZMQ=ON`、`PLOUTUS_BUILD_AMQP=ON`、高 GLIBCXX 适配器 **OFF**、`PLOUTUS_BUILD_TESTS=ON`
4. `cmake --build . --target ut`
5. `ctest --output-on-failure -R ploutus_ut`

本地最小单测可与上式一致；若不需要中间件用例，可省略 `PLOUTUS_BUILD_ZMQ` / `PLOUTUS_BUILD_AMQP`（相应 `middleware/` 源不会编入 `ut`）。

---

## 添加新单测的约定

1. **目录**：与被测模块一致（改 `trade_server_t` → `trade/`；改 `regression_t` → `strategy/` 或 `bridge/`）。
2. **注册**：在 [`CMakeLists.txt`](CMakeLists.txt) 的 `_ut_srcs` 中追加 `.cpp`。
3. **配置**：优先 [`config_fake.h`](config_fake.h) 的 `init_conf()` / `init_conf_zero_risk()`，或 `_load_conf` 追加 JSON；避免依赖仓库外绝对路径。
4. **假柜台**：
   - 通用 TD：`trade/td_fake.*`
   - 策略专用：`strategy/td_fake.*`
   - 仅需记录发单/撤单/查询：参考 `trade_server_test.cpp` 内联 `recording_td_t`
5. **标签**：`TEST_CASE("…", "[模块][子场景]")`，便于 `./ut "[tag]"` 与 CI 局部调试。
6. **regression 类测试**：复用 [`regression_fixture.h`](strategy/regression_fixture.h) + `regression.smoke` 策略块；bridge 侧用 `fill_pb_md` / `SerializeAsString` + `feed`。

性能或超长用例请加 `[hide]`，避免拖慢默认 `ploutus_ut`。

---

## 用例规模（参考）

| 范围 | 约略 `TEST_CASE` 数 |
|------|---------------------|
| 默认 `ploutus_ut`（CI 全开 ZMQ/AMQP，不含 `[hide]`） | **~50** |
| 含 `[hide][perf]` 等性能用例 | **~53** |
| 无中间件（未开 ZMQ/AMQP） | **~37** |
| `./ut "[regression]"`（策略 + bridge，均带该标签） | **8** |
| `./ut "[bridge]"` | **4** |
| `./ut "[trade_server]"` | **5** |
| 其中策略 `[regression]` 仅 | **4** |

以 `./ut --list-tests` 为准。

---

## 相关文档

- [docs/CATCH2.md](../docs/CATCH2.md) — Catch2 学习指南（语法、fixture、学习路径）
- [docs/README.md](../docs/README.md) — `docs/` 分类索引
- [CONTRIBUTING.md](../docs/CONTRIBUTING.md) — 贡献者测试流程
- [LEARNING.md](../docs/LEARNING.md) Phase 8 — 何时为新适配器补单测
- [CI_REPLAY.md](../docs/CI_REPLAY.md) — 录播冒烟与 CI
- [TROUBLESHOOTING.md](../docs/TROUBLESHOOTING.md) — 构建/运行排错
- [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) §9 — 策略层测试与 regression 专节链接
- [TRADE_SERVER.md](../docs/TRADE_SERVER.md) — `trade_server_t` 行为与单测
- [BACKTEST.md](../docs/BACKTEST.md) §13 — bridge / 策略冒烟与 CI
- [src/core/README.md](../src/core/README.md) — 核心布局
