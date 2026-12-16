# mintrade / ploutus

**Ploutus** 是一套面向国内期货、证券等市场的 C++ 量化交易框架（Python 2.7 策略层）。**mintrade** 为本仓库名，也是 CMake 的唯一配置入口；可执行产物与 Python 包名均为 **ploutus**。

[![CI](https://img.shields.io/badge/CI-GitHub%20Actions-2088FF?logo=github-actions&logoColor=white)](.github/workflows/ci.yml)

## 项目概览

### 能做什么

- **实盘交易**：对接 **10** 家柜台适配器（CTP、XTP、REM、USTP 及 L2/深度等，见 [ADAPTERS.md](docs/ADAPTERS.md)；每家需自备厂商 SDK）。
- **行情与信号**：订阅 tick/深度，经 **Signal Server** 计算并推送因子（多算法、订阅合并）。
- **策略执行**：C++ 侧以 `regression_t` 等回归/量价策略为主；Python 可挂载 `Strategy`、条件单、控制台下单及 `ploutus.strategy` 子包。
- **行情分发**：可选 ZeroMQ、RabbitMQ，将统一 Protobuf 行情推给外部进程。
- **回测与研究**：历史回放（`MdReplayer`）、bridge 回测、tick/信号 dump；Python（`src/examples/python/`）与 C++ demo（`build/bin/demo_*`），见 [BACKTEST.md](docs/BACKTEST.md)。
- **数据落盘**：文件系统 journal（`db/`）。

### 命名对照

| 名称 | 含义 |
|------|------|
| **mintrade** | Git 仓库 / 工程根目录（`CMakeLists.txt` 所在路径） |
| **ploutus** | CMake `project` 名、Python 包名、`cmake --build` 默认目标 |
| **`build/ploutus/`** | 运行时目录（`libc_mod.so`、厂商 `.so` 副本、Python 脚本） |
| **`build/bin/`** | C++ demo（`demo_*`，`-DPLOUTUS_BUILD_CPP_EXAMPLES=ON` 时） |
| **`libs/`** | 静态库（`libploutus_core.a` / `libploutus_live.a` / `libploutus_backtest.a`、汇总的 `libploutus.a`、各适配器 `.a`） |
| **`include/ploutus/`** | 对外稳定 C++ 头文件前缀（symlink → `src/core/`） |

术语（Md/Td/Ss/Ts）见 [MODULES.md](docs/MODULES.md)；`src/core/` 子目录见 [src/core/README.md](src/core/README.md)。

运行时的分层和线程（行情 → 因子 → 策略事件线程 → 交易命令队列 → 每账户一个交易核心，对账、恢复、告警）见 **[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)**。下图是代码目录的分层。

### 架构分层

```mermaid
flowchart TB
    subgraph L1["Python 2.7 · src/python/scripts/ → build/ploutus/"]
        Py["mkt · prc · db · backtest · conf"]
        CMod["ctypes → libc_mod.so"]
        Py --> CMod
    end

    subgraph L2["可选中间件 · src/middleware/"]
        MW["ZMQ / AMQP 行情中继"]
    end

    subgraph L3["柜台适配器 · src/adapters/"]
        Adp["CTP · XTP · REM · USTP …<br/>厂商 SDK → md_exchange_t / td_exchange_t"]
    end

    subgraph L4["C++ 核心 · src/core/ → libploutus_core / _live / _backtest.a"]
        direction TB
        Ex["exchange<br/>Md / Td · 回放 · 仿真"]
        subgraph svc["服务"]
            direction LR
            Ss["Signal Server<br/>因子 · PUB_SIG"]
            Ts["Trade Server<br/>下单 · 撤单 · 查询"]
        end
        Apps["pricer 策略/工具 · bridge 回测 · db journal<br/>protobuf msg_t · interface sender/receptor"]
        Ex --> Ss & Ts --> Apps
    end

    CMod --> Ex
    MW --> Adp
    Adp --> Ex

    classDef py fill:#f5f3ff,stroke:#7c3aed,stroke-width:2px,color:#4c1d95
    classDef mw fill:#e0f2fe,stroke:#0369a1,stroke-width:2px,color:#0c4a6e
    classDef adp fill:#eef2ff,stroke:#4338ca,stroke-width:2px,color:#1e1b4b
    classDef core fill:#ecfdf5,stroke:#059669,stroke-width:2px,color:#064e3b
    classDef svc fill:#fff7ed,stroke:#ea580c,stroke-width:2px,color:#7c2d12

    class Py,CMod py
    class MW mw
    class Adp adp
    class Ex,Apps core
    class Ss,Ts svc
```

CMake 自顶向下：`src/core` → 可选 `middleware/*` → 各 `src/adapters/*`（SDK 缺失时跳过）→ `src/python`（`libc_mod.so`）→ 可选 `tests/`、`src/examples/cpp`。根 [CMakeLists.txt](CMakeLists.txt) 为唯一配置入口。

**语言标准**：全项目 **C++17 上限**（不得引入 C++20 特性）。**消息模型**：全链路 `protobuf::msg_t` + `i::sender_i` / `i::receptor_i`（[SENDER_RECEPTOR.md](docs/SENDER_RECEPTOR.md)、[PROTOBUF.md](docs/PROTOBUF.md)）。类型码分区：行情 `0x000x`、交易 `0x100x`、信号 `0x200x`、策略 `0x300x`。

### 数据流

**实盘**与回测共用 Protobuf + sender/receptor；差异在 Md/Td 来源（柜台或 ZMQ/AMQP，非 `MdReplayer`）与真实 Td（非 `td_sim_i`）。七阶段业务链、时序图见 **[E2E_PIPELINE.md](docs/E2E_PIPELINE.md)**。

典型组装：`conf.add` 四类 JSON → `mkt.Md` / `mkt.Td`（或 `ZmqMd`）→ `mkt.Ss(md)` + `mkt.Ts(td)` → `prc.Strategy(...)` → `strat.start()` + `md.run()`。骨架：[`trade_server.py`](src/examples/python/live/trade_server.py)、[`demo_live_trading_system`](src/examples/cpp/live/demo_live_trading_system.cpp)。配置见 [CONFIG.md](docs/CONFIG.md)、[`ploutus_env.py`](src/examples/python/ploutus_env.py)。

**回测**三条路径：

| 模式 | 输入 | 要点 | 入口 |
|------|------|------|------|
| tick 落盘 | `*.new` | `MdReplayer` → dump，**无策略 PnL** | `replay.py` |
| **路径 A** 单次回放 | `*.new` | 录播 → Signal Server **实时算因子** → Strategy | [BACKTEST.md](docs/BACKTEST.md)、`run_factor_replay.py` |
| **路径 B** bridge | `*.market_update` | 预写 tick+因子 → `RegressionFast`（`td_sim_i`） | [BACKTEST.md](docs/BACKTEST.md)、[bridge/README.md](src/core/backtest/bridge/README.md) |

### 各层索引

| 层 | 路径 | 权威文档 |
|----|------|----------|
| 适配器 | `src/adapters/` | [ADAPTERS.md](docs/ADAPTERS.md)、[VENDOR_SDK.md](docs/VENDOR_SDK.md) |
| exchange | `src/core/exchange/` | [core/README.md](src/core/README.md) |
| signal | `src/core/signal/` | [signal/README.md](src/core/signal/README.md) |
| trade | `src/core/trade/` | [TRADE_SERVER.md](docs/TRADE_SERVER.md) |
| pricer / 策略 | `src/core/pricer/` | [pricer/strategy/README.md](src/core/pricer/strategy/README.md) |
| bridge | `src/core/backtest/bridge/` | [bridge/README.md](src/core/backtest/bridge/README.md) |
| middleware | `src/middleware/` | [ZMQ.md](docs/ZMQ.md)、[AMQP.md](docs/AMQP.md) |
| Python 绑定 | `src/python/` | 下文 [Python 用法](#python-用法) |
| 示例 | `src/examples/` | [examples/README.md](src/examples/README.md)、[cpp/README.md](src/examples/cpp/README.md) |

### 目录结构

```
mintrade/
├── CMakeLists.txt          # 唯一 CMake 入口
├── cmake/                  # 工具链、第三方、适配器宏
├── scripts/                # build-*.sh、run-ploutus.sh（见 scripts/README.md）
├── include/ploutus/        # 公共头 symlink → src/core/
├── libs/                   # 静态库 .a 输出
├── docs/                   # 专篇文档（docs/README.md）
├── thirdparty/             # vendored 源码 + fetch-vendor.sh
├── tests/                  # Catch2 单测（-DPLOUTUS_BUILD_TESTS=ON）
└── src/
    ├── core/               # C++ 核心
    ├── adapters/           # 柜台适配器
    ├── middleware/         # zmq、amqp
    ├── python/             # libc_mod.so + scripts/
    └── examples/           # python/ 联调 + cpp/ demo
```

构建产物：**静态库** `libs/`；**运行时** `build/ploutus/`（`libc_mod.so`、Python 包、厂商 `.so`）；**C++ demo** `build/bin/`；**RPM**（可选）`build/dist/`。录播小样在 `src/examples/python/replayed_futures/`；生成：`bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py`。

### 适用场景

统一多柜台行情/信号/下单、C++ 低延迟 + Python 2.7 策略运维、录播回放与回归回测。**仅支持 Linux（CentOS 7 / RHEL7 系）CMake 构建**。

---

## 环境要求

| 项 | 要求 |
|----|------|
| OS | CentOS 7 / RHEL7 系 |
| 编译器 | C++17（推荐 devtoolset-10 / GCC 10） |
| CMake | ≥ 3.22（`bootstrap-centos7.sh` 经 pip 安装） |
| Python | 2.7（策略层 + `libc_mod.so` 绑定） |

---

## 依赖说明

框架级第三方库（解析见 [`cmake/PloutusThirdparty.cmake`](cmake/PloutusThirdparty.cmake)）。**厂商 SDK 不在此列**，须按 [VENDOR_SDK.md](docs/VENDOR_SDK.md) 放入 `src/adapters/*`。

**默认 CMake**：`PLOUTUS_USE_SYSTEM_LIBS=OFF`、`PLOUTUS_USE_THIRDPARTY=ON`、`PLOUTUS_USE_SYSTEM_PROTOBUF=OFF`。spdlog、simdjson 不论哪种方式都用仓库拉下来的固定版本。

| 库 | 版本 | 用途 | 来源（默认） |
|----|------|------|--------------|
| spdlog | 1.15.0 | 异步日志 | **始终 bundled** |
| simdjson | 5.4.1 | JSON 配置与报文（`ploutus/json/json.h` 封装） | **始终 bundled**（单头文件 `simdjson.h` + `simdjson.cpp`，下载时校验 SHA-256） |
| Disruptor-cpp | commit 7d5b3c2 | 策略事件队列（多生产者环形缓冲，`strategy_engine_t`） | **始终 bundled**（随仓库携带，Apache-2.0；去掉了 Boost 依赖，改动见 [`thirdparty/disruptor-cpp/PLOUTUS.md`](thirdparty/disruptor-cpp/PLOUTUS.md)） |
| protobuf | 2.6.1 | `msg_t` 线协议 | vendored（可改系统） |
| libzmq | 4.1.6 | ZMQ 中间件 | vendored |
| rabbitmq-c | 0.14.0 | AMQP 中间件 | vendored |
| Boost.Filesystem | 系统 ≥1.53 | 路径/配置 IO | **仅系统** |
| Catch2 | 1.12.2 | 单测头文件 | 仅测试（`fetch-vendor.sh --catch-only`） |

**离线拉取**（新克隆必做 spdlog + simdjson）：

```bash
bash thirdparty/fetch-vendor.sh --required             # 最小：spdlog + simdjson
bash thirdparty/fetch-vendor.sh --vendored-only        # 全量 vendored
```

simdjson 运行时按 CPU 自动选实现（haswell / icelake 等），不需要 `-march`；要求 GCC ≥ 7.4（推荐的 devtoolset-10 满足）。

参数表与系统包覆盖见 [`thirdparty/fetch-vendor.sh`](thirdparty/fetch-vendor.sh) `--help`；系统 `-devel` 包列表见 `scripts/bootstrap-centos7.sh`（[scripts/README.md](scripts/README.md)）。

---

## 快速开始

### 1. 系统依赖（root，首次）

```bash
sudo bash scripts/bootstrap-centos7.sh
```

### 2. 编译

```bash
scl enable devtoolset-10 bash
rm -rf build                    # 切换工具链 / CMake 选项后建议
bash scripts/build-centos7.sh   # 全量；最小/回放见「构建方式」
```

SDK 放置：[VENDOR_SDK.md](docs/VENDOR_SDK.md)。从零上手：[LEARNING.md](docs/LEARNING.md)。

### 3. 安装 Python 包

```bash
cd build && python2 setup.py install --force
pip2 install pyzmq   # bootstrap 已装可跳过
```

### 4. 运行示例

```bash
# 录播入门
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/replay.py

# Ts + Ss + Strategy（仿真 Td + 回放）
bash scripts/run-ploutus.sh python2 src/examples/python/live/trade_server.py

# 带因子回测（路径 A）
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/run_factor_replay.py

# C++ demo（build-replay.sh 默认编 demo）
bash scripts/build-replay.sh
bash scripts/run-cpp-demos.sh              # 24 个离线 demo
bash scripts/run-cpp-demos.sh backtest       # 3 个因子快烟
```

未 `pip install` 时：`export PYTHONPATH="$(pwd)/build/ploutus:${PYTHONPATH}"`。脚本与 conf 细节见 [scripts/README.md](scripts/README.md)、[examples/README.md](src/examples/README.md)。

---

## 构建方式

在**仓库根**执行。运行时 **`${BUILD_DIR:-./build}/ploutus/`**，静态库 **`libs/`**。**权威说明** → [scripts/README.md](scripts/README.md)。

| 预设 | 脚本 | 用途 |
|------|------|------|
| 全量 | `build-centos7.sh` | 全部适配器 + ZMQ/AMQP；SDK 缺失时 CMake 跳过 |
| 最小 | `build-minimal.sh` | CTP + 核心 + ZMQ/AMQP；关闭高 GLIBCXX 柜台 |
| 回放 | `build-replay.sh` | 仅 CTP + 核心 + C++ demo；中间件 OFF |

> **路径陷阱**：在 `build/` 内执行脚本且未设 `BUILD_DIR` 会产生 `build/build/ploutus/`。始终在仓库根调用，或显式 `BUILD_DIR=...`。

**EL7 与高 GLIBCXX 柜台**：除 CTP 外的柜台默认不编；GXMD/GXL2P/USTPL2/DCEL2 的厂商 `.so` 还需要较高 GLIBCXX，需要时手动 `-DPLOUTUS_BUILD_*=ON` 并用 devtoolset 运行。详见 [CONTRIBUTING.md](docs/CONTRIBUTING.md)。

**编译与运行**：Python/C++ 均需 devtoolset-10 的 `libstdc++` → 优先 **`run-ploutus.sh`**。libpcap soname、CXXABI 等 → [TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)。

**单元测试**（默认 OFF）：Catch2、`build-ut/`、`ploutus_ut` → [tests/README.md](tests/README.md)。

### CMake 手动配置

```bash
scl enable devtoolset-10 bash
bash thirdparty/fetch-vendor.sh --vendored-only
mkdir -p build && cd build

cmake .. \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=../cmake/toolchains/centos7-devtoolset-10.cmake \
  -DPLOUTUS_USE_SYSTEM_LIBS=OFF \
  -DPLOUTUS_USE_THIRDPARTY=ON \
  -DPLOUTUS_USE_SYSTEM_PROTOBUF=OFF

cmake --build . --target ploutus -j$(nproc)
cmake --build . --target cpp_demos -j$(nproc)   # 需 -DPLOUTUS_BUILD_CPP_EXAMPLES=ON
```

### 常用 CMake 选项

> 「默认」列指根目录裸 `cmake ..`（`CMakeLists.txt`）。`build-centos7.sh` 在 EL7 上对高 GLIBCXX 柜台额外 OFF；`build-minimal.sh` / `build-replay.sh` 关闭更多模块。

| 选项 | 默认 | 说明 |
|------|------|------|
| `PLOUTUS_USE_SYSTEM_LIBS` | OFF | OFF → vendored；ON → 系统包 |
| `PLOUTUS_USE_THIRDPARTY` | ON | 在 `thirdparty/` 编译；须 `PLOUTUS_USE_SYSTEM_LIBS=OFF` |
| `PLOUTUS_USE_SYSTEM_PROTOBUF` | OFF | OFF → vendored protobuf 2.6.1 |
| `PLOUTUS_BUILD_PYTHON` | ON | 构建 `libc_mod.so` |
| `PLOUTUS_COPY_PYTHON_SCRIPTS` | ON | 复制 Python 脚本到运行时目录 |
| `PLOUTUS_BUILD_ZMQ` / `PLOUTUS_BUILD_AMQP` | ON | 中间件 |
| `PLOUTUS_BUILD_CTP` | ON | CTP 期货 |
| `PLOUTUS_BUILD_*`（USTP/REM/XTP 等） | OFF | 实盘只用 CTP，其余柜台默认不编，需要时 `=ON`；SDK 缺失时跳过；完整矩阵见 [ADAPTERS.md](docs/ADAPTERS.md) |
| `PLOUTUS_BUILD_CPP_EXAMPLES` | OFF | C++ demo → `build/bin/demo_*`；`build-replay.sh` 默认 ON |
| `PLOUTUS_BUILD_TESTS` | OFF | `ut` + `ctest -R ploutus_ut` |
| `PLOUTUS_BUILD_RPM` | OFF | [packaging/README.md](packaging/README.md) |
| `CMAKE_BUILD_TYPE` | Release | Debug 时加 `-g` |

各柜台 SDK 须手动放入 `src/adapters/<name>/<version>/`（[VENDOR_SDK.md](docs/VENDOR_SDK.md)）。缺失时 CMake 跳过该适配器，也可显式 `-DPLOUTUS_BUILD_*=OFF`。

---

## C++ 头文件

对外稳定头文件：**`include/ploutus/`**，编译时使用 `#include <ploutus/...>`：

```cpp
#include <ploutus/time/clock_t.h>
#include <ploutus/exchange/md_exchange_t.h>
#include <ploutus/log/logger_t.h>
```

`include/ploutus/<module>/` symlink 至 `src/core/<module>/`。维护：`bash scripts/create-include-symlinks.sh`。详见 [include/ploutus/README.md](include/ploutus/README.md)。

中间件（非 `ploutus/` 前缀）：`#include <zmq/md_exchange_t.h>`、`#include <amqp/md_server_t.h>` 等 → [ZMQ.md](docs/ZMQ.md)、[AMQP.md](docs/AMQP.md)。

---

## 运行时目录 `build/ploutus/`

| 内容 | 说明 |
|------|------|
| `libc_mod.so` | Python ctypes 扩展 |
| `mkt.py`、`prc.py`、`db.py` 等 | 从 `src/python/scripts/` 复制 |
| `ver.py` | 版本（`PROJECT_VERSION` + git hash） |
| 厂商 `.so` | CMake 从适配器 SDK 目录复制 |
| `protobuf/` | 生成的 Python protobuf |

C++ demo 在 **`build/bin/`**；静态库在 **`libs/`**。安装：`cd build && python2 setup.py install --force`。

---

## Python 用法

Python 2.7 经 **ctypes** 调用 `libc_mod.so`：

| 模块 | 作用 |
|------|------|
| `mkt` | `Md` / `Td` / `Ss` / `Ts` |
| `prc` | `Strategy` — C++ 策略启动 |
| `db` | 文件系统 journal |
| `backtest` | bridge 回测 |
| `log` | 日志封装 |

示例脚本在 import 前调用 **`ploutus_env.setup()`**（解析 `PLOUTUS_HOME`、`LD_LIBRARY_PATH`、protobuf 路径）。完整列表 → [examples/README.md](src/examples/README.md)。

**版本**：构建后在 `build/ploutus/ver.py` 写入 `VERSION`：

```bash
bash scripts/run-ploutus.sh python2 -c "import ploutus_env; ploutus_env.setup(); from ploutus import ver; print ver.VERSION"
```

---

## 示例与回测

| 类型 | 位置 | 索引 |
|------|------|------|
| Python 联调 | `src/examples/python/`（脚本 + 录播目录；示例 conf 在 `config/`） | [examples/README.md](src/examples/README.md) |
| C++ demo | `src/examples/cpp/`（**37** 个可执行 `demo_*`） | [cpp/README.md](src/examples/cpp/README.md) |

**带因子回测**（路径 A/B 对比、配置对齐、C++ 等价 demo）→ **[BACKTEST.md](docs/BACKTEST.md)**。示例 conf 在 `config/`，脚本和 C++ demo 默认就读这里，换目录设 `PLOUTUS_CONFIG_DIR`（`signals.conf`、`symbol_list.conf`、`strategy_info.conf`、`strategy.conf`、`risk.conf`），字段见 [CONFIG.md](docs/CONFIG.md)。

```bash
bash scripts/build-replay.sh
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/run_factor_replay.py   # 路径 A
# 路径 B：dump_market_update.py → run_factor_backtest.py（见 BACKTEST.md）
```

---

## 适配器

SDK 放置与 CMake 跳过 → [VENDOR_SDK.md](docs/VENDOR_SDK.md)。Md/Td/L2 能力矩阵、Python `type` 常量 → [ADAPTERS.md](docs/ADAPTERS.md)。

> **Python `type`**：`mkt.Md` / `mkt.Td` 的 `type` 取值见 [ADAPTERS.md § type 速查](docs/ADAPTERS.md#python-工厂-type-速查)（Md 0–13、Td 0–4）。请用 `mkt.Md.CTP`、`mkt.Td.REM` 等命名常量，不要写死整数。

---

## 常见问题

构建失败、第三方缺失、CTP 链接、CXXABI / libpcap、拒单、回测 PnL=0 等 → **[TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)**。脚本用法 → [scripts/README.md](scripts/README.md)。

---

## CI

GitHub Actions [`.github/workflows/ci.yml`](.github/workflows/ci.yml) 在 CentOS 7 容器内：

| 步骤 | 内容 |
|------|------|
| bootstrap | `bootstrap-centos7.sh` |
| 构建 | `build-centos7.sh` → 校验 `build/ploutus/libc_mod.so` |
| 冒烟 | `run-ploutus.sh` 加载 `libc_mod.so` |
| 录播 | 生成小样 → `verify_replay_sample.py` → `MdReplayer`（[CI_REPLAY.md](docs/CI_REPLAY.md)） |
| 单测 | 独立 `build-ut/` + `ctest -R ploutus_ut`（[tests/README.md](tests/README.md)） |

触发：`push` / `pull_request` 到 `main` 或 `master`。本地快速对齐：`build-minimal.sh` 或 `build-replay.sh`。

---

## 文档

**完整索引**（阅读顺序、按角色速查）→ **[docs/README.md](docs/README.md)**

| 分类 | 入口 |
|------|------|
| 入门 / 架构 | [MODULES.md](docs/MODULES.md)、[ARCHITECTURE.md](docs/ARCHITECTURE.md)、[LEARNING.md](docs/LEARNING.md)、[core/README.md](src/core/README.md) |
| 全链路 / 消息 | [SENDER_RECEPTOR.md](docs/SENDER_RECEPTOR.md)、[E2E_PIPELINE.md](docs/E2E_PIPELINE.md)、[PROTOBUF.md](docs/PROTOBUF.md) |
| 信号与策略 | [signal/README.md](src/core/signal/README.md)、[SIGNAL_TO_ORDER.md](docs/SIGNAL_TO_ORDER.md)、[CONFIG.md](docs/CONFIG.md)、[TRADE_SERVER.md](docs/TRADE_SERVER.md) |
| 因子学习（可选） | [SIGNAL_LEARNING.md](docs/SIGNAL_LEARNING.md) |
| 回测 | [BACKTEST.md](docs/BACKTEST.md)、[bridge/README.md](src/core/backtest/bridge/README.md)、[CI_REPLAY.md](docs/CI_REPLAY.md) |
| 适配器 / SDK | [ADAPTERS.md](docs/ADAPTERS.md)（13 适配器、Md/Td type 0–13/0–4）、[VENDOR_SDK.md](docs/VENDOR_SDK.md)、[ADAPTERS_UPGRADE.md](docs/ADAPTERS_UPGRADE.md) |
| 中间件 | [ZMQ.md](docs/ZMQ.md)、[AMQP.md](docs/AMQP.md) |
| 构建 / 贡献 / 单测 | [CONTRIBUTING.md](docs/CONTRIBUTING.md)、[NAMING.md](docs/NAMING.md)、[scripts/README.md](scripts/README.md)、[tests/README.md](tests/README.md) |
| 示例 | [examples/README.md](src/examples/README.md)、[cpp/README.md](src/examples/cpp/README.md) |
| 排错 / 迁移 | [TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)、[PYTHON_MIGRATION.md](docs/PYTHON_MIGRATION.md) |

**新人最短路径**：[docs/README.md](docs/README.md) §推荐阅读路径，或 [LEARNING.md](docs/LEARNING.md) Phase 0–8。

---

## 开发与贡献

- 构建脚本 → [scripts/README.md](scripts/README.md)；贡献约定 → [CONTRIBUTING.md](docs/CONTRIBUTING.md)
- 单测 → [tests/README.md](tests/README.md)；命名 → [NAMING.md](docs/NAMING.md)
- 新增/升级适配器 → [VENDOR_SDK.md](docs/VENDOR_SDK.md)、[ADAPTERS_UPGRADE.md](docs/ADAPTERS_UPGRADE.md)
- Python 迁移规划 → [PYTHON_MIGRATION.md](docs/PYTHON_MIGRATION.md)

提交前建议：`bash scripts/build-centos7.sh` + `ctest -R ploutus_ut`。

---

## 历史说明

- 日志用仓库自带的 **spdlog 1.15.0**（异步），不需要系统 `spdlog-devel`。
- JSON 原来用 jsoncpp，已换成仓库自带的 **simdjson 5.4.1**（`src/core/json/` 封装，取值规则沿用 jsoncpp），不再需要 `jsoncpp-devel`。
- 系统包链接：`-DPLOUTUS_USE_SYSTEM_LIBS=ON -DPLOUTUS_USE_THIRDPARTY=OFF`。
- `src/core/fix/` 已恢复 FIX 消息类型头，供 `broker_t` WIP；**未编入 `ploutus_core`**。主链路仍走 Protobuf + Signal/Trade Server。
