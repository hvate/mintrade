# mintrade / ploutus

> **命名**：clone 目录可叫 **mintrade**，运行时一律 **ploutus**（CMake 工程名、Python 包、`build/ploutus/`）。

> **CI 徽章**：本工作区未检测到 Git `origin` remote。Fork 到 GitHub 后，可将下方徽章换为  
> `[![CI](https://github.com/<org>/<repo>/actions/workflows/ci.yml/badge.svg)](https://github.com/<org>/<repo>/actions/workflows/ci.yml)`  
> （将 `<org>/<repo>` 替换为实际仓库，例如 `myteam/mintrade`）。

[![CI](https://img.shields.io/badge/CI-GitHub%20Actions-2088FF?logo=github-actions&logoColor=white)](.github/workflows/ci.yml)

**Ploutus** 是一套面向国内期货、证券等市场的 C++ 量化交易框架（Python 2.7 策略层）。**mintrade** 为本仓库名，也是 CMake 的唯一配置入口；可执行产物与 Python 包名均为 **ploutus**（版本见根目录 `CMakeLists.txt`，当前 **3.7.x**）。

## 项目概览

### 能做什么

- **实盘交易**：对接 CTP、XTP、REM、USTP、DFITC、OES 等（见 [ADAPTERS.md](docs/ADAPTERS.md) 矩阵；每家为独立适配器，需自备厂商 SDK）。
- **行情与信号**：订阅 tick/深度，经内置 **Signal Server** 计算并推送因子（支持多算法与订阅合并）。
- **策略执行**：C++ 侧以 `regression_t` 等回归/量价类策略为主；Python 可挂载 `Strategy`、条件单、控制台下单及 `ploutus.strategy` 子包。
- **行情分发**：可选 ZeroMQ、RabbitMQ 服务，把统一 Protobuf 行情推给外部进程。
- **回测与研究**：历史文件回放（`MdReplayer`）、bridge 回测、tick/信号 dump、滑点与数据统计；Python（`src/examples/python/`）与 C++ demo（`build/ploutus/demo_*`），见 [BACKTEST.md](docs/BACKTEST.md)。
- **数据落盘**：文件系统 journal 存储行情与相关记录（`db/`）。

### mintrade 与 ploutus 命名

| 名称 | 含义 |
|------|------|
| **mintrade** | Git 仓库 / 工程根目录（`CMakeLists.txt` 所在路径） |
| **ploutus** | CMake `project` 名、Python 包名、`cmake --build` 默认目标 |
| **`build/ploutus/`** | 运行时目录（`libc_mod.so`、厂商 `.so` 副本、复制的 Python 脚本、C++ demo 二进制） |
| **`libs/`** | 静态库输出（`libploutus.a`、各适配器 `.a`） |
| **`include/ploutus/`** | 对外稳定 C++ 头文件前缀（symlink → `src/core/`） |

### 架构与模块

术语对照（Md/Td/Ss/Ts、目录中文名）见 [MODULES.md](docs/MODULES.md)；`src/core/` 子目录总览见 [src/core/README.md](src/core/README.md)。

#### 分层总览

```
┌─────────────────────────────────────────────────────────────────┐
│  Python 2.7（src/python/scripts/ → build/ploutus/）               │
│  mkt / prc / db / backtest / conf  →  ctypes → libc_mod.so      │
└────────────────────────────┬────────────────────────────────────┘
                             │
┌────────────────────────────▼────────────────────────────────────┐
│  可选中间件（src/middleware/）  ZMQ / AMQP 行情中继              │
└────────────────────────────┬────────────────────────────────────┘
                             │
┌────────────────────────────▼────────────────────────────────────┐
│  柜台适配器（src/adapters/）  CTP / XTP / REM / USTP / OES …     │
│  厂商 SDK → md_exchange_t / td_exchange_t                        │
└────────────────────────────┬────────────────────────────────────┘
                             │
┌────────────────────────────▼────────────────────────────────────┐
│  C++ 核心（src/core/ → libploutus.a）                            │
│  exchange(Md/Td/回放) → Signal Server(因子) + Trade Server(下单) → pricer(策略/工具)  │
│  bridge(回测) · db(journal) · protobuf(msg_t) · interface        │
└─────────────────────────────────────────────────────────────────┘
```

CMake 自顶向下大致为：`src/core`（`ploutus_core`）→ 可选 `middleware/*` → 各 `src/adapters/*`（`PloutusAdapter.cmake` 按 SDK 存在与否跳过）→ `src/python`（`libc_mod.so`）→ 可选 `tests/`、`src/examples/cpp`（`cpp_demos`）。根目录 [CMakeLists.txt](CMakeLists.txt) 为唯一配置入口；选项表见下文 [常用 CMake 选项](#常用-cmake-选项)。

**语言标准（C++17 上限）**：全项目最高 **C++17**——根 `CMakeLists.txt` 设 `CMAKE_CXX_STANDARD 17`、`CMAKE_CXX_STANDARD_REQUIRED ON`；各目标经 `ploutus_apply_common_compile_options()` 声明 `cxx_std_17`。不得引入 C++20 特性（如 `std::format`、`std::source_location`）或 `-std=c++20`。日志 bundled spdlog 使用 fmt 后端（`SPDLOG_USE_STD_FORMAT=OFF`）。

**统一消息模型**：全链路走 `protobuf::msg_t`（`type` + `buf`）与 `i::sender_i::send` / `i::receptor_i::recv`（概念导读见 [SENDER_RECEPTOR.md](docs/SENDER_RECEPTOR.md)；类型码与 payload 见 [PROTOBUF.md](docs/PROTOBUF.md)）。类型码分区：行情 `0x000x`、交易 `0x100x`、信号 `0x200x`、策略 `0x300x`（部分 TODO）。替换柜台、插入 ZMQ/AMQP 或换录播源时，上层 Signal Server / Trade Server / 策略接口不变。

#### 数据流（实盘）

实盘与回测共用 **Protobuf `msg_t` + sender/receptor**（[SENDER_RECEPTOR.md](docs/SENDER_RECEPTOR.md)）；实盘差异在 **Md/Td 来源**（柜台或 ZMQ/AMQP 客户端，非 `MdReplayer`）与 **真实 Td**（非 `td_sim_i`）。**七阶段业务链**、时序图与 demo 命令见 **[E2E_PIPELINE.md](docs/E2E_PIPELINE.md)**。

典型组装：`conf.add` 四类 JSON → `mkt.Md` / `mkt.Td`（或 `ZmqMd`）→ `mkt.Ss(md)` + `mkt.Ts(td)` → `prc.Strategy(name, day, ts, ss)` → `strat.start()` + `md.run()`。骨架见 [`trade_server.py`](src/examples/python/trade_server.py)、C++ [`demo_live_trading_system`](src/examples/cpp/demo_live_trading_system.cpp)。环境变量与 conf 字段见 [CONFIG.md](docs/CONFIG.md)、[`ploutus_env.py`](src/examples/python/ploutus_env.py)。

#### 数据流（回测）

| 模式 | 输入 | 链路要点 | 文档 |
|------|------|----------|------|
| 仅 tick 落盘 | `*.new` | `MdReplayer` → `TickDumper` / FileSysDb，**无策略 PnL** | `replay.py` |
| **路径 A** 单次回放 | `*.new` | 录播 → Signal Server **实时算因子** → Trade Server + `prc.Strategy` | [BACKTEST.md](docs/BACKTEST.md)、[`run_factor_replay.py`](src/examples/python/run_factor_replay.py)、[`demo_historical_tick_replay`](src/examples/cpp/demo_historical_tick_replay.cpp) |
| **路径 B** bridge 批量 | `*.market_update` | `SignalDumper` 预写 tick+因子 → `RegressionFast`（仿真 `td_sim_i`） | [BACKTEST.md](docs/BACKTEST.md)、[bridge/README.md](src/core/bridge/README.md) |

Python：`backtest.RegressionFast` / `BridgeMarketdata` 等封装 bridge C++ 类型；C++ 对等 demo 见 [src/examples/cpp/README.md](src/examples/cpp/README.md)（31 个 `demo_*`，`run-cpp-demos.sh` 默认跑 24 个离线 demo，`backtest` 分组 3 个快烟）。

#### 各层职责（索引）

| 层 | 路径 | 职责 | 权威文档 |
|----|------|------|----------|
| **适配器** | `src/adapters/` | 对接 CTP、XTP、REM、USTP、DFITC、OES 等；编译为 `libctp.a` 等并链入 `libc_mod.so` | [ADAPTERS.md](docs/ADAPTERS.md)、[VENDOR_SDK.md](docs/VENDOR_SDK.md) |
| **exchange** | `src/core/exchange/` | `md_exchange_t` / `td_exchange_t` 抽象、`MdReplayer`、`td_sim_i`、FTDC 通用骨架 | [core/README.md](src/core/README.md) § exchange |
| **signal** | `src/core/signal/` | `signal_server_t`、`calc_t`、`map_reducer_t`、算法工厂；`signals.conf` 驱动 | [signal/README.md](src/core/signal/README.md)、[algorithm/README.md](src/core/signal/algorithm/README.md) |
| **trade** | `src/core/trade/` | `trade_server_t`、订单/持仓、自成交检查、策略注册 | [TRADE_SERVER.md](docs/TRADE_SERVER.md) |
| **pricer** | `src/core/pricer/` | Tick/Bar、条件单、回调 Pricer、dump 工具；**策略在 `strategy/`** | [pricer/README.md](src/core/pricer/README.md)、[pricer/strategy/README.md](src/core/pricer/strategy/README.md) |
| **bridge** | `src/core/bridge/` | 录播 + 仿真 TD 驱动 `regression_t`，汇总 PnL/成交统计 | [bridge/README.md](src/core/bridge/README.md) |
| **db** | `src/core/db/` | 文件 journal（`FileSysDb`） | `db.py`、`replay.py` |
| **middleware** | `src/middleware/` | 将统一 Protobuf 行情经 ZMQ / RabbitMQ 转发 | [ZMQ.md](docs/ZMQ.md)、[AMQP.md](docs/AMQP.md) |
| **Python 绑定** | `src/python/` | `c_mod` 目标 → `libc_mod.so`；脚本复制到 `build/ploutus/` | 下文 [Python 用法](#python-用法) |
| **示例** | `src/examples/` | Python 联调（**39** 个脚本；目录共 **42** 个 `.py`，另含 `ploutus_env.py` 等 3 个工具）+ C++ `demo_*`（31 个） | [examples/README.md](src/examples/README.md)、[cpp/README.md](src/examples/cpp/README.md) |

**第三方依赖（构建层）**：框架库默认走 **thirdparty vendored**（zeromq、rabbitmq-c、protobuf、jsoncpp）；**spdlog 1.15 始终 bundled**（默认 `-DPLOUTUS_USE_BUNDLED_JSONCPP=ON`）。离线固定版本见 [第三方库依赖](#第三方库依赖) 与 `bash thirdparty/fetch-vendor.sh`。

### 目录结构

```
mintrade/                          # 仓库根（本 README 所在目录）
├── CMakeLists.txt                 # 唯一 CMake 配置入口
├── cmake/                         # PloutusCommon、PloutusThirdparty、适配器、工具链等
│   └── toolchains/
│       └── centos7-devtoolset-10.cmake
├── scripts/
│   ├── README.md                  # 构建/运行脚本说明（build-*.sh、run-ploutus.sh 等）
│   ├── bootstrap-centos7.sh       # 首次安装 yum / pip 系统依赖（需 root）
│   ├── build-centos7.sh           # 全量配置并编译（默认 BUILD_DIR=./build）
│   ├── build-minimal.sh           # CTP + 核心 + ZMQ/AMQP；关闭需 GLIBCXX_3.4.21+ 的柜台
│   ├── build-replay.sh            # 回放 / 回测：仅 CTP + 核心 + C++ demo；中间件 OFF
│   ├── run-ploutus.sh             # 运行时 LD_LIBRARY_PATH（devtoolset libstdc++）
│   ├── run-cpp-demos.sh           # 分组串行 C++ demo（默认 core=24；backtest=3 快烟）
│   ├── create-include-symlinks.sh # 维护 include/ploutus/ → src/core/ 符号链接
│   ├── fix-libpcap-soname.sh      # libpcap.so.0.8 soname 兼容
│   └── check-libpcap.sh           # 检查 / 修复 libpcap soname
├── include/ploutus/               # 稳定公共头文件（symlink → src/core/）
├── libs/                          # 静态库 .a 输出目录
├── packaging/                     # RPM 打包说明（PLOUTUS_BUILD_RPM）
├── docs/                          # 专篇文档；索引见 docs/README.md
├── thirdparty/                    # vendored 源码与 fetch-vendor.sh（见「第三方库依赖」）
├── tests/                         # Catch2 单元测试（-DPLOUTUS_BUILD_TESTS=ON）
│   ├── time/ core/ trade/ md/ signal/ strategy/ bridge/ utils/ middleware/
│   └── README.md
├── build/ploutus/                 # 运行时包（构建后生成，勿提交）
└── src/
    ├── core/                      # C++ 核心：exchange、signal、trade、pricer、fix、bridge、db…
    ├── adapters/                  # 柜台/行情适配器（ctp、xtp、rem…）
    ├── middleware/                # zmq、amqp 行情服务
    ├── python/                    # libc_mod.so 源码与 scripts/（mkt、prc、db…）
    └── examples/                  # python/ 联调脚本与 conf；cpp/ 回测 demo
        ├── python/                # 39 个联调脚本 + 3 工具 .py + conf + replayed_futures/
        ├── cpp/                   # 31 个 demo_* 源文件
        └── replayed_futures → python/replayed_futures   # 兼容旧路径
```

| 路径 | 说明 |
|------|------|
| `src/core/` | C++ 实现：exchange、signal（[README](src/core/signal/README.md)、[algorithm](src/core/signal/algorithm/README.md)）、trade、pricer/strategy（[README](src/core/pricer/strategy/README.md)）、`fix/`（FIX 消息类型，供 `broker_t` 等 WIP）、bridge、db 等（见 [src/core/README.md](src/core/README.md)） |
| `src/adapters/` | 各柜台适配器；每家需自带厂商 SDK（见 [docs/VENDOR_SDK.md](docs/VENDOR_SDK.md)） |
| `src/middleware/` | ZeroMQ / RabbitMQ 行情转发 |
| `src/python/scripts/` | Python 包源码；构建时复制到 `build/ploutus/` |
| `src/examples/python/` | **39** 个联调脚本（目录共 **42** 个 `.py`，另含 `ploutus_env.py`、`generate_replay_sample.py`、`verify_replay_sample.py`）+ 示例 conf + `replayed_futures/`（详见 [src/examples/README.md](src/examples/README.md)） |
| `src/examples/cpp/` | **31 个** C++ 回测 / 实盘骨架 demo（CMake 目标 `cpp_demos` → `build/ploutus/demo_*`；见 [cpp/README.md](src/examples/cpp/README.md)） |
| `tests/` | 单元测试目标 `ut`，`ctest -R ploutus_ut`（约 50 例）；按模块分子目录，见 [tests/README.md](tests/README.md) |
| `thirdparty/` | 默认 vendored 构建 zeromq/rabbitmq-c/protobuf/jsoncpp；spdlog 始终 bundled；离线见 [第三方库依赖](#第三方库依赖) 与 `fetch-vendor.sh` |
| `docs/` | 专篇文档（[docs/README.md](docs/README.md) 分类索引） |

构建产物分两处：**静态库**在 `libs/`；**运行时包**在 `build/ploutus/`（`libc_mod.so`、厂商 `.so` 副本、Python 脚本、`setup.py`、C++ demo）。`build/` 内 CMake 生成文件为构建产物，请勿与源码混淆。

**示例回放数据**：`src/examples/python/replayed_futures/` 含小样（`20161111.new`、`rb20161111.new`、`20161111.market_update` 等）；完整日录播（如大文件 `20161111`）需自行准备。旧路径 `src/examples/replayed_futures` 为指向 `examples/python/replayed_futures` 的符号链接。生成小样：`bash scripts/run-ploutus.sh python2 src/examples/python/generate_replay_sample.py`。

### 谁适合使用

- 需要 **统一框架** 管理多柜台行情、信号与下单的团队
- 以 **C++ 低延迟路径** 为主、用 **Python 2.7** 做策略参数与运维脚本的量化研发
- 需要 **录播回放、信号/模型 dump、回归类策略回测** 的研究环境

本项目 **仅支持 Linux（CentOS 7 / RHEL7 系）上的 CMake 构建**。

---

## 环境要求

- **CentOS 7**（或其他 RHEL7 系）
- **C++17** 编译器
- **CMake ≥ 3.22**（`bootstrap-centos7.sh` 会通过 pip 安装新版 cmake）
- Python 2.7（策略与 `libc_mod.so` 绑定）

---

## 依赖说明

### 第三方库依赖

Ploutus 链接的**框架级**第三方库如下（解析逻辑见 [`cmake/PloutusThirdparty.cmake`](cmake/PloutusThirdparty.cmake)、vendored 子工程见 [`thirdparty/CMakeLists.txt`](thirdparty/CMakeLists.txt)）。**厂商柜台 SDK** 不在此表，须按 [VENDOR_SDK.md](docs/VENDOR_SDK.md) 放入 `src/adapters/*`（由 `PLOUTUS_BUILD_*` 控制是否编译）。

**默认 CMake**：`PLOUTUS_USE_SYSTEM_LIBS=OFF`、`PLOUTUS_USE_THIRDPARTY=ON`、`PLOUTUS_USE_SYSTEM_PROTOBUF=OFF`、`PLOUTUS_USE_BUNDLED_JSONCPP=ON`。

| 库 | 固定 / 典型版本 | 用途 | 来源（默认 → 可选） | 相关 CMake 选项 |
|----|-----------------|------|---------------------|-----------------|
| **spdlog** | **1.15.0** | 异步日志（`logger_t`） | **始终 bundled**（`thirdparty/spdlog-1.15.0`）；不用系统 `spdlog-devel` | （无开关；每次克隆需 `fetch-vendor.sh --spdlog-only`） |
| **jsoncpp** | **1.9.5** | JSON 配置（`conf_t`、`signals.conf` 等） | 默认 **vendored**（`thirdparty/jsoncpp-1.9.5`）；`-DPLOUTUS_USE_SYSTEM_LIBS=ON` 时走系统 `jsoncpp-devel` 或 bundled 回退 | `PLOUTUS_USE_THIRDPARTY`、`PLOUTUS_USE_BUNDLED_JSONCPP` |
| **protobuf** | vendored **2.6.1** / 系统 `protobuf-devel` | `msg_t` 线协议、`.proto` 编译 | 默认 **vendored** `protobuf-2.6.1`；`-DPLOUTUS_USE_SYSTEM_LIBS=ON` 或 `-DPLOUTUS_USE_SYSTEM_PROTOBUF=ON` 时用系统包 | `PLOUTUS_USE_SYSTEM_PROTOBUF`、`PLOUTUS_USE_THIRDPARTY` |
| **libzmq** (ZeroMQ) | vendored **4.1.6** / 系统 | `src/middleware/zmq/` 行情中继 | 默认 **vendored**；系统包需 `-DPLOUTUS_USE_SYSTEM_LIBS=ON -DPLOUTUS_USE_THIRDPARTY=OFF` | `PLOUTUS_USE_THIRDPARTY`；中间件另需 `PLOUTUS_BUILD_ZMQ` |
| **rabbitmq-c** | vendored **0.14.0** / 系统 | `src/middleware/amqp/`（`librabbitmq` C 客户端） | 默认 **vendored**（**CMake ≥ 3.22**）；系统包见 `-DPLOUTUS_USE_SYSTEM_LIBS=ON`（EL7 扁平 `amqp.h` 时 CMake 注入 `cmake/rabbitmq-c-system-compat`） | `PLOUTUS_USE_THIRDPARTY`；中间件另需 `PLOUTUS_BUILD_AMQP` |
| **Boost.Filesystem** | 系统 `boost-devel`（≥ 1.53） | 路径与配置 IO（如 `conf_t`） | **仅系统**（`ploutus_link_boost_filesystem()`） | — |
| **pthread** | 系统 glibc | 线程（全目标 `-pthread`） | **系统**（`find_package(Threads)`） | — |
| **Catch2** | **1.12.2**（单头） | 单元测试（`tests/`，约 50 例） | **仅测试**：`fetch-vendor.sh --catch-only`；不参与 `ploutus` 链接 | `PLOUTUS_BUILD_TESTS` |
| **pyzmq** | pip 包 | Python 侧 ZMQ 示例 | **pip2**（`bootstrap-centos7.sh` 安装） | — |

**离线 / 固定版本源码**：在仓库根执行 `bash thirdparty/fetch-vendor.sh`（[`thirdparty/fetch-vendor.sh`](thirdparty/fetch-vendor.sh)）。版本号与上表 vendored 列一致；常用参数：

| 场景 | 命令 |
|------|------|
| 任意新克隆（必做） | `bash thirdparty/fetch-vendor.sh --spdlog-only` |
| jsoncpp bundled（默认） | `bash thirdparty/fetch-vendor.sh --jsoncpp-only`（或与 spdlog 一并拉取） |
| 全量 vendored（无 Catch2） | `bash thirdparty/fetch-vendor.sh --vendored-only` |
| 单测头文件 | `bash thirdparty/fetch-vendor.sh --catch-only` |
| 缺某一 vendored 树 | `--jsoncpp-only` / `--zeromq-only` / `--protobuf-only` / `--rabbitmq-only`（见 `--help`） |

vendored 全量构建示例：

```bash
bash thirdparty/fetch-vendor.sh --vendored-only
cmake .. -DPLOUTUS_USE_THIRDPARTY=ON -DPLOUTUS_USE_SYSTEM_LIBS=OFF
# 若要用 vendored protobuf 2.6.1，再加：-DPLOUTUS_USE_SYSTEM_PROTOBUF=OFF
```

> **jsoncpp 默认 bundled**：`PLOUTUS_USE_BUNDLED_JSONCPP=ON`（默认）时 CMake 编译 `thirdparty/jsoncpp-1.9.5`（需 `fetch-vendor.sh --jsoncpp-only` 或 `--vendored-only`）；设为 **OFF** 则优先系统 `jsoncpp-devel`，无系统库时可 bundled 回退。

> **版本号说明**：rabbitmq-c 为 **0.x** 客户端库版本，与 RabbitMQ Server 或 ZeroMQ 的 4.x 无关。

### 系统包（可选覆盖）

若改回 **系统包**（`-DPLOUTUS_USE_SYSTEM_LIBS=ON -DPLOUTUS_USE_THIRDPARTY=OFF`），通过 yum 安装以下开发包（`scripts/bootstrap-centos7.sh` 会一并安装）：

| 软件包 | 用途 |
|----|------|
| `devtoolset-10-gcc-c++`、`devtoolset-10-binutils` | GCC 10 编译器（C++17） |
| `cmake3`、`make`、`git` | 构建工具 |
| `boost-devel` | Boost 头文件（Filesystem 等，如 `conf_t`） |
| `protobuf-devel` | Protobuf 消息编译与链接 |
| `jsoncpp-devel` | JSON 配置解析（**可选**；默认 bundled jsoncpp 1.9.5，见 `PLOUTUS_USE_BUNDLED_JSONCPP`） |
| `zeromq-devel` | ZeroMQ 中间件 |
| `librabbitmq-devel` | RabbitMQ C 客户端（`librabbitmq`） |
| `zlib-devel` | 压缩 |
| `openssl-devel`、`libcurl-devel` | 网络 / TLS |
| `libuuid-devel`、`libffi-devel` | UUID、FFI |
| `python2-devel`、`python2-pip` | Python 扩展 |
| `rpm-build`、`libtool`、`pkgconfig`、`autoconf`、`automake` | 打包与辅助工具 |
| `libpcap`、`libpcap-devel` | 部分厂商 `.so`（如 gxl2p、oescap）依赖 `libpcap.so.0.8` soname；`bootstrap-centos7.sh` 会安装并运行 `fix-libpcap-soname.sh` |

pip：`pyzmq`（bootstrap 脚本会 `pip2 install pyzmq`）。可选：`python2-numpy` / `python-pandas`（`symbol_info_process.py` 运维脚本）。

> **版本说明：** AMQP 中间件使用的是 [rabbitmq-c](https://github.com/alanxz/rabbitmq-c)（`librabbitmq` C 客户端），版本号为 **0.x**，与 RabbitMQ Server 或 ZeroMQ 的 4.x 版本号无关。

### spdlog（bundled 1.15，异步）

spdlog 见上表 [**第三方库依赖**](#第三方库依赖)。`logger_t` 使用 **spdlog 1.15 异步日志**：`init_thread_pool(8192, 1)` + `create_async`（stdout 彩色 sink / 文件 sink）。控制台 ANSI 着色遵循 TTY 检测；`NO_COLOR` 关闭着色，`PLOUTUS_LOG_COLOR=1` 可强制开启。GCC 7 上可能走 header-only 目标（见 `PloutusThirdparty.cmake` 注释）。

### CMake 依赖选项（汇总）

| 选项 | 默认 | 说明 |
|------|------|------|
| `PLOUTUS_USE_SYSTEM_LIBS` | **OFF** | **OFF** 时在 `thirdparty/` 编译 zeromq、rabbitmq-c、protobuf、jsoncpp；**ON** 时链接系统包 |
| `PLOUTUS_USE_THIRDPARTY` | **ON** | 在 `thirdparty/` 内编译上述库；须 **`PLOUTUS_USE_SYSTEM_LIBS=OFF`** |
| `PLOUTUS_USE_BUNDLED_JSONCPP` | **ON** | 编译 bundled jsoncpp 1.9.5；**OFF** 时优先系统 `jsoncpp-devel` |
| `PLOUTUS_USE_SYSTEM_PROTOBUF` | **OFF** | **OFF** 时在 `thirdparty/` 编 `protobuf-2.6.1`；**ON** 或 `-DPLOUTUS_USE_SYSTEM_LIBS=ON` 时用系统 `protobuf-devel` |

---

## CentOS 7 快速开始

### 1. 安装系统依赖（root，首次）

```bash
sudo bash scripts/bootstrap-centos7.sh
```

安装编译器、CMake（≥ 3.22）、上述系统开发包及 `pyzmq`。

### 2. 编译

```bash
# 推荐 devtoolset-10（C++17）；build-centos7.sh 会自动检测并选用
scl enable devtoolset-10 bash

# 完全重编（切换工具链 / CMake 选项后建议）
rm -rf build

# 在仓库根目录（全量构建；CTP 聚焦或回放见下方「构建方式」）
bash scripts/build-centos7.sh
```

三种预设脚本（全量 / 最小 / 回放）、`-DPLOUTUS_BUILD_*` 选项表及输出路径说明见 **[构建方式](#构建方式)**。SDK 放置见 [docs/VENDOR_SDK.md](docs/VENDOR_SDK.md)；从零上手见 [docs/LEARNING.md](docs/LEARNING.md)。

### 3. 安装 Python 包

```bash
cd build
python2 setup.py install --force
pip2 install pyzmq   # bootstrap 已装则可跳过
```

### 4. 运行示例

示例按语言分目录：**Python** 在 `src/examples/python/`，**C++ 回测 demo** 在 `src/examples/cpp/`（索引见 [src/examples/README.md](src/examples/README.md)）。

```bash
# 推荐：run-ploutus.sh 设置 libstdc++ 与 LD_LIBRARY_PATH（在仓库根目录执行）
bash scripts/run-ploutus.sh python2 src/examples/python/replay.py

bash scripts/run-ploutus.sh python2 src/examples/python/trade_server.py   # 按需改柜台参数

# 带因子回测入门（路径 A，见 BACKTEST.md）
bash scripts/run-ploutus.sh python2 src/examples/python/run_factor_replay.py

# C++ demo（build-replay.sh 默认 -DPLOUTUS_BUILD_CPP_EXAMPLES=ON；共 31 个，见下方「示例」）
bash scripts/build-replay.sh
bash scripts/run-cpp-demos.sh              # 默认 core：24 个离线 demo
bash scripts/run-cpp-demos.sh backtest     # 快烟：3 个因子 demo
```

未 `pip install` 时也可手动 `export PYTHONPATH="$(pwd)/build/ploutus:${PYTHONPATH}"`。更多脚本与 conf 路径见 [示例](#示例)、[回测快速入门](#回测快速入门) 与 [BACKTEST.md](docs/BACKTEST.md)。

---

## 构建方式

在**仓库根目录**执行；运行时包在 **`${BUILD_DIR:-./build}/ploutus/`**，静态库在 **`libs/`**。**脚本用法、环境变量、追加 CMake 参数与 CI 对齐步骤**见 **[scripts/README.md](scripts/README.md)**（本节的权威来源）。最小/回放预设与 GLIBCXX 说明见 [CONTRIBUTING.md](docs/CONTRIBUTING.md)。

| 预设 | 脚本 | 用途 |
|------|------|------|
| 全量 | `build-centos7.sh` | 全部适配器 + ZMQ/AMQP；SDK 缺失时 CMake 跳过（[VENDOR_SDK.md](docs/VENDOR_SDK.md)） |
| 最小 | `build-minimal.sh` | **CTP ON** + 核心 + ZMQ/AMQP；关闭 USTP、DFITC、REM、XTP、OES、OESCAP、SIPUI、REMD 及 GXMD/GXL2P/USTPL2/DCEL2（厂商 `.so` 需 GLIBCXX_3.4.21+） |
| 回放 | `build-replay.sh` | **仅 CTP** + 核心 + C++ demo（`-DPLOUTUS_BUILD_CPP_EXAMPLES=ON`）；**ZMQ/AMQP OFF**；柜台 OFF 集合同 minimal |

```bash
scl enable devtoolset-10 bash
bash scripts/build-centos7.sh          # 或 build-minimal.sh / build-replay.sh
bash scripts/run-ploutus.sh python2 src/examples/python/replay.py
```

> **路径陷阱：** 在 `build/` 内执行 `bash ../scripts/build-centos7.sh` 且未设 `BUILD_DIR` 会产生 `build/build/ploutus/`。始终在仓库根调用，或显式 `BUILD_DIR=...`（见 [scripts/README.md](scripts/README.md)）。

**单元测试**（默认 `-DPLOUTUS_BUILD_TESTS=OFF`）：Catch2、`build-ut/`、`ploutus_ut` 与标签过滤见 **[tests/README.md](tests/README.md)**。

**编译与运行注意**：编译与运行 Python 均需 devtoolset-10 的 `libstdc++` → 优先 **`run-ploutus.sh`**；libpcap soname 见 [TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)。

**EL7 与高 GLIBCXX 柜台**：根 `CMakeLists.txt` 中 `PLOUTUS_BUILD_GXMD`、`PLOUTUS_BUILD_GXL2P`、`PLOUTUS_BUILD_USTPL2`、`PLOUTUS_BUILD_DCEL2`、`PLOUTUS_BUILD_OESCAP` 默认 **ON**（裸 `cmake ..` 会尝试编这些适配器）。`build-centos7.sh` 在 CentOS 7 上对上述五项及同脚本内其它高 GLIBCXX 预设为 **OFF**，避免链接系统 `libstdc++` 时缺 `GLIBCXX_3.4.21+`；需要时手动 `-DPLOUTUS_BUILD_*=ON` 并用 devtoolset 运行。手动 `cmake` 与各 `PLOUTUS_BUILD_*` 完整表见下方 **[常用 CMake 选项](#常用-cmake-选项)**。

---

## CMake 手动配置

与 `scripts/build-centos7.sh`（及 `build-minimal.sh` / `build-replay.sh`）等价的手动步骤（在仓库根目录）：

```bash
scl enable devtoolset-10 bash
bash thirdparty/fetch-vendor.sh --vendored-only   # 首次或缺 vendored 树时
mkdir -p build && cd build

cmake .. \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=../cmake/toolchains/centos7-devtoolset-10.cmake \
  -DPLOUTUS_USE_SYSTEM_LIBS=OFF \
  -DPLOUTUS_USE_THIRDPARTY=ON \
  -DPLOUTUS_USE_SYSTEM_PROTOBUF=OFF

# 仅编译核心 + 已安装 SDK 的适配器（关闭缺失 SDK 的模块）
cmake .. -DPLOUTUS_BUILD_XTP=OFF

cmake --build . --target ploutus -j$(nproc)

# C++ demo（需 -DPLOUTUS_BUILD_CPP_EXAMPLES=ON）
cmake --build . --target cpp_demos -j$(nproc)
```

运行时目录始终为 **`<BUILD_DIR>/ploutus/`**（例如 `./build/ploutus/`）。

### 常用 CMake 选项

> **与 `build-centos7.sh` 的差异**：下表「默认」列指根目录 **`cmake ..` 裸配置**（`CMakeLists.txt`）。`build-centos7.sh` 在 EL7 上额外将 **GXMD / GXL2P / USTPL2 / DCEL2 / OESCAP** 设为 **OFF**（见上节）；`build-minimal.sh` / `build-replay.sh` 还关闭更多柜台与（回放脚本）中间件。

| 选项 | 默认 | 说明 |
|------|------|------|
| `PLOUTUS_USE_SYSTEM_LIBS` | **OFF** | **OFF** 时在 `thirdparty/` 编译 zeromq、rabbitmq-c、protobuf、jsoncpp；**ON** 时链接系统包 |
| `PLOUTUS_USE_BUNDLED_JSONCPP` | **ON** | bundled jsoncpp 1.9.5；**OFF** 时用系统 `jsoncpp-devel` |
| `PLOUTUS_USE_THIRDPARTY` | **ON** | 在 `thirdparty/` 内编译上述库；须 **`PLOUTUS_USE_SYSTEM_LIBS=OFF`** |
| `PLOUTUS_USE_SYSTEM_PROTOBUF` | **OFF** | **OFF** 时编 vendored `protobuf-2.6.1`；**ON** 时用系统 `protobuf-devel` |
| `PLOUTUS_BUILD_PYTHON` | ON | 构建 `libc_mod.so` |
| `PLOUTUS_COPY_PYTHON_SCRIPTS` | ON | 将 `src/python/scripts` 复制到运行时目录 |
| `PLOUTUS_BUILD_ZMQ` | ON | ZeroMQ 行情服务 |
| `PLOUTUS_BUILD_AMQP` | ON | RabbitMQ 行情服务 |
| `PLOUTUS_BUILD_CTP` | ON | CTP 期货 |
| `PLOUTUS_BUILD_USTP` | ON | USTP |
| `PLOUTUS_BUILD_DFITC` | ON | DFITC |
| `PLOUTUS_BUILD_REM` | ON | REM |
| `PLOUTUS_BUILD_XTP` | ON | XTP 证券 |
| `PLOUTUS_BUILD_OES` | ON | 宽睿 OES |
| `PLOUTUS_BUILD_OESCAP` | ON | OES CAP |
| `PLOUTUS_BUILD_SIPUI` | ON | SIPUI |
| `PLOUTUS_BUILD_REMD` | ON | REM 深度行情 |
| `PLOUTUS_BUILD_GXMD` | ON | 国信行情 |
| `PLOUTUS_BUILD_GXL2P` | ON | 中金所 L2 |
| `PLOUTUS_BUILD_USTPL2` | ON | USTP L2 |
| `PLOUTUS_BUILD_DCEL2` | ON | 大商所 L2 |
| `PLOUTUS_BUILD_CPP_EXAMPLES` | OFF | C++ 回测 demo（`src/examples/cpp/`，共 31 个 → `build/ploutus/demo_*`，聚合目标 **`cpp_demos`**）；`build-replay.sh` 默认 **ON**；中间件 demo 另需 `PLOUTUS_BUILD_AMQP` / `PLOUTUS_BUILD_ZMQ` |
| `PLOUTUS_BUILD_TESTS` | OFF | 单元测试 `ut` + `ctest -R ploutus_ut`（仅需 `fetch-vendor.sh --catch-only` 提供 Catch2 v1.x 头文件） |
| `PLOUTUS_BUILD_RPM` | OFF | 构建 `ploutus_rpm` 目标（Python `bdist_rpm`，见 [packaging/README.md](packaging/README.md)） |
| `CMAKE_BUILD_TYPE` | Release | Debug 时加 `-g` |

各柜台目录需自带厂商 SDK（`.so`/头文件），**无法从公开源下载，须手动放入**对应版本目录（例如 `src/adapters/ctp/v6.3.15/lib/`）。**获取方式、各柜台必需文件名与运行时拷贝说明**见 **[docs/VENDOR_SDK.md](docs/VENDOR_SDK.md)**。SDK 缺失时 CMake 会跳过该适配器目标，`mkt.cpp` 中对应类型返回 `nullptr` 并写日志；也可显式关闭 `PLOUTUS_BUILD_*`。仓库内每个适配器只保留**当前构建使用**的 SDK 版本目录（例如 CTP `v6.3.15`）。

---

## C++ 头文件约定

对外稳定头文件位于 **`include/ploutus/`**，编译时使用 **`#include <ploutus/...>`** 前缀：

```cpp
#include <ploutus/time/clock_t.h>
#include <ploutus/exchange/md_exchange_t.h>
#include <ploutus/log/logger_t.h>
```

`include/ploutus/<module>/` 为指向 `src/core/<module>/` 的符号链接；实现仍在 `src/core/`。稳定模块：`time`、`interface`、`log`、`exchange`、`signal`（因子架构见 [src/core/signal/README.md](src/core/signal/README.md)、[algorithm/README.md](src/core/signal/algorithm/README.md)）、`trade`、`protobuf`、`utils`，以及 `pricer`、`bridge`、`conf`。维护脚本：`bash scripts/create-include-symlinks.sh`。详见 [include/ploutus/README.md](include/ploutus/README.md)。

中间件（非 `include/ploutus/` 前缀，由 CMake 将 `src/middleware/` 加入 include path）：

```cpp
#include <zmq/md_exchange_t.h>
#include <zmq/md_server_t.h>
#include <amqp/md_exchange_t.h>
#include <amqp/md_server_t.h>
```

详见 [ZMQ.md](docs/ZMQ.md)、[AMQP.md](docs/AMQP.md)。

---

## 运行时目录 `build/ploutus/`

构建目标 `ploutus` 完成后，该目录通常包含：

| 内容 | 说明 |
|------|------|
| `libc_mod.so` | Python ctypes 扩展 |
| `mkt.py`、`prc.py`、`db.py` 等 | 从 `src/python/scripts/` 复制的包 |
| `ver.py` | 版本字符串（`PROJECT_VERSION` + git hash） |
| 厂商 `.so` | 由 CMake 从各适配器 SDK 目录复制 |
| `protobuf/` | 生成的 Python protobuf |
| `demo_*` | C++ 回测 demo（`-DPLOUTUS_BUILD_CPP_EXAMPLES=ON` 时） |

静态库（`libploutus.a`、`libctp.a` 等）在仓库根 **`libs/`**，不在 `build/ploutus/`。

安装 Python 包：`cd build && python2 setup.py install --force`（使用生成的 `setup.py`）。

---

## Python 用法

Python 2.7 通过 **ctypes** 调用 `libc_mod.so`，主要模块（复制到 `build/ploutus/` 后可直接 `import`）：

| 模块 | 作用 |
|------|------|
| `mkt` | `Md` / `Td` / `Ss` / `Ts` — 行情、交易、信号与交易服务 |
| `prc` | `Strategy` — C++ 策略启动 |
| `db` | 文件系统 journal |
| `backtest` | bridge 回测 |
| `log` | 日志封装 |

各示例脚本在 import 前调用 **`ploutus_env.setup()`**（见 `src/examples/python/ploutus_env.py`），解析 `PLOUTUS_HOME`、`PLOUTUS_REPLAY_DIR`、`LD_LIBRARY_PATH`，并将 `build/protobuf/` 下的 `*_pb2.py` 挂到 `ploutus.protobuf`（支持 `from ploutus.protobuf.market_data_t_pb2 import ...`）。完整脚本列表见下方 **[示例](#示例)** 与 [src/examples/README.md](src/examples/README.md)。

---

## 示例

示例源码在 **`src/examples/`**：**Python**（`python/`，39 个联调脚本 + 3 工具 `.py` + conf + `replayed_futures/`）与 **C++ demo**（`cpp/`，31 个 `demo_*` → `build/ploutus/`）。旧路径 `src/examples/<script>.py` 已迁移至 `src/examples/python/`。

**权威索引**（逐脚本说明、环境变量、覆盖度矩阵）→ **[src/examples/README.md](src/examples/README.md)**。C++ demo 构建、`cpp_demos`、`run-cpp-demos.sh` 与 Python 对照表 → **[src/examples/cpp/README.md](src/examples/cpp/README.md)**。带因子回测路径 A/B → **[BACKTEST.md](docs/BACKTEST.md)**。

```bash
# Python 入门
bash scripts/run-ploutus.sh python2 src/examples/python/replay.py

# 带因子回测（路径 A）
bash scripts/run-ploutus.sh python2 src/examples/python/run_factor_replay.py

# C++ demo（build-replay.sh 默认编 demo；run-cpp-demos.sh 默认 core=24 离线 demo，backtest=3 快烟）
bash scripts/build-replay.sh && bash scripts/run-cpp-demos.sh backtest
```

各脚本在 import 前调用 **`ploutus_env.setup()`**；示例 conf 与录播小样见 [CONFIG.md](docs/CONFIG.md)、[CI_REPLAY.md](docs/CI_REPLAY.md)。

---

## 回测快速入门

带 Signal Server 因子的策略回测有两条主路径（**A. 单次回放** / **B. 两阶段 bridge**），另有 tick 落盘（无策略 PnL）。完整对比、命令、配置对齐与 C++ 等价 demo 见 **[BACKTEST.md](docs/BACKTEST.md)**（本主题的权威说明）；bridge C++ 内部见 [src/core/bridge/README.md](src/core/bridge/README.md)。

```bash
bash scripts/build-replay.sh
bash scripts/run-ploutus.sh python2 src/examples/python/run_factor_replay.py   # 路径 A
# 路径 B：dump_market_update.py → run_factor_backtest.py（见 BACKTEST.md）
# C++ 路径 A 等价：build/ploutus/demo_historical_tick_replay（见 src/examples/cpp/README.md）
```

配置目录默认 **`src/examples/python/`**（`signals.conf`、`symbol_list.conf`、`strategy_info.conf`、`strategy.conf`（系数/逻辑）、`risk.conf`（限额；缺省 max 为 0 会拒单））；字段说明见 [CONFIG.md](docs/CONFIG.md)。

---

## 适配器（`src/adapters/`）

厂商 SDK 放置、版本目录、CMake 跳过行为见 **[VENDOR_SDK.md](docs/VENDOR_SDK.md)**。**Md/Td/L2/query 能力矩阵、Python `type` 常量、EL7 默认 build** 见 **[ADAPTERS.md](docs/ADAPTERS.md)**（权威）。中间件：`src/middleware/zmq/`、`amqp/`（见 [ZMQ.md](docs/ZMQ.md)、[AMQP.md](docs/AMQP.md)）。

### 已移除的适配器

下列 type **已从仓库移除**（无 `src/adapters/` 目录、无 `PLOUTUS_BUILD_*`），放置厂商 `.so` 也无法恢复：**LTS / LTS_L2**（Md type 1/2）、**HTJS / GVA / HXMD**（Md 4/20/25）、**MA**（Md 13）、**LTS 交易**（Td type 1）；**`mkt.Qd` / `new_lts_qd`** 绑定已删。

调用时 `new_md` / `new_td` 走 `fail_md` / `fail_td`：C++ 打 **erro** 日志（含 message 与 `type=`）并返回 **`nullptr`**；Python 侧 **`Md`** 会立刻 `RuntimeError`，**`Td`** 无 `_require_handle`，可能延迟到 `Ts` / 下单才暴露。完整 type / message 表见 **[ADAPTERS.md § 已移除适配器](docs/ADAPTERS.md#已移除适配器)**、[VENDOR_SDK.md § 已从仓库移除的柜台](docs/VENDOR_SDK.md#已从仓库移除的柜台无-cmake-适配器)。

---

## 常见问题

> **完整排错表**（含流程图、拒单、QUERY、中间件）：[docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)。**脚本用法**：[scripts/README.md](scripts/README.md)。

### 链接 `libc_mod.so` 时找不到 CTP 库

CTP SDK 的 `thostmduserapi_se.so` / `thosttraderapi_se.so` 无 `lib` 前缀。CMake 在配置阶段会自动在 `src/adapters/ctp/v6.3.15/lib/` 创建 `libthost*.so` 符号链接。若仍报错，删除 `build/` 后重新运行 `bash scripts/build-centos7.sh`。

### 找不到 jsoncpp / zeromq 等系统库

**jsoncpp** 默认 bundled：运行 `bash thirdparty/fetch-vendor.sh --jsoncpp-only` 后重新配置；或 `-DPLOUTUS_USE_BUNDLED_JSONCPP=OFF` 改用系统 `jsoncpp-devel`。**zeromq / rabbitmq-c** 默认 vendored：运行 `bash scripts/build-centos7.sh` 会自动 `fetch-vendor` 缺失树；若改回系统包，安装 `-devel` 并 `-DPLOUTUS_USE_SYSTEM_LIBS=ON -DPLOUTUS_USE_THIRDPARTY=OFF`。

### 找不到 bundled spdlog

运行 `bash thirdparty/fetch-vendor.sh --spdlog-only`，然后重新配置构建。不需要安装 `spdlog-devel`。

### CMake 版本不足

CentOS 7 自带 `cmake3` 为 3.17。`bootstrap-centos7.sh` 会通过 pip 安装 `cmake>=3.22`；也可手动安装新版 cmake 二进制，并确保 `cmake --version` 满足要求。

### 清理构建目录

```bash
rm -rf build
scl enable devtoolset-10 bash
bash scripts/build-centos7.sh
```

与「快速开始 → 编译」相同；也可只删 `build/` 后重跑脚本，无需手动保留 CMake 缓存。

### 运行 Python 示例时找不到 libstdc++.so.6（CXXABI_1.3.11 等）

`libc_mod.so` 由 **devtoolset-10** 的 GCC 链接，运行时需要 devtoolset 的 `libstdc++.so.6`。推荐：

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/replay.py
# 或先 source 再手动运行：
# source scripts/run-ploutus.sh && python2 src/examples/python/replay.py
```

脚本会启用 devtoolset-10（若已安装）、将 `build/ploutus`（或 `PLOUTUS_HOME`）与 devtoolset 的 lib 目录加入 `LD_LIBRARY_PATH`。

### 加载 gxl2p / oescap 时报 libpcap.so.0.8

部分厂商库依赖旧 soname **`libpcap.so.0.8`**。`sudo bash scripts/bootstrap-centos7.sh` 会安装 **`libpcap`** 并运行 **`scripts/fix-libpcap-soname.sh`**（系统 `/lib64` 与 `build/ploutus/` 本地 symlink）。若仍缺 soname：`sudo bash scripts/fix-libpcap-soname.sh` 或 `bash scripts/check-libpcap.sh --fix`。检查：`bash scripts/check-libpcap.sh`。

---

## CI

GitHub Actions 工作流 [`.github/workflows/ci.yml`](.github/workflows/ci.yml) 在 **CentOS 7** 容器内执行与本地相同的步骤：

1. `scripts/bootstrap-centos7.sh`（含可选 `scripts/check-libpcap.sh --warn-only`）
2. `scripts/build-centos7.sh`（devtoolset-10）→ 校验 **`build/ploutus/libc_mod.so`**（**不**构建 `cpp_demos` / C++ demo）
3. `scripts/run-ploutus.sh` Python 冒烟：加载 **`libc_mod.so`**（捕获 GLIBCXX / 运行时库问题）
4. **Replay smoke**：生成 `rb1705` 录播小样 → `verify_replay_sample.py` → `MdReplayer.run()`（见 [CI_REPLAY.md](docs/CI_REPLAY.md)）
5. 独立 **`build-ut/`** 目录：`bash thirdparty/fetch-vendor.sh --catch-only` → `cmake`（`-DPLOUTUS_USE_SYSTEM_LIBS=ON`、`-DPLOUTUS_USE_THIRDPARTY=OFF`、高 GLIBCXX 柜台 **OFF**：GXMD/GXL2P/USTPL2/DCEL2/OESCAP）→ `-DPLOUTUS_BUILD_TESTS=ON` → **`ctest -R ploutus_ut`**（见 [tests/README.md](tests/README.md)）

| 项 | 说明 |
|----|------|
| 触发 | `push` / `pull_request` 到 `main` 或 `master` |
| 主 job 构建目标 | CMake 目标 **`ploutus`**（默认 vendored thirdparty）；**不含** `cpp_demos` |
| 柜台 SDK | 仓库内 `src/adapters/*/lib/` 若含厂商 `.so` 则参与链接；缺失时 CMake **自动跳过** 该适配器（见 `cmake/PloutusAdapter.cmake`），无需在 CI 中手写 `-DPLOUTUS_BUILD_*=OFF` |
| 单元测试 job | 独立 `build-ut/`；**系统库**模式（`PLOUTUS_USE_SYSTEM_LIBS=ON`、`PLOUTUS_USE_THIRDPARTY=OFF`）+ 高 GLIBCXX 适配器 OFF；Catch2 经 **`bash thirdparty/fetch-vendor.sh --catch-only`** |
| 快速本地构建 | CTP 聚焦：`bash scripts/build-minimal.sh`；回放：`bash scripts/build-replay.sh`（见 [构建方式](#构建方式)） |

Fork 到 GitHub 并配置 remote 后，可将 README 顶部的 CI 徽章换为 GitHub Actions 动态徽章（见该节引用说明）。

---

## 文档

**完整索引**（分类表、阅读顺序、按角色速查）→ **[docs/README.md](docs/README.md)**

| 分类 | 入口文档 |
|------|----------|
| **入门 / 架构** | [MODULES.md](docs/MODULES.md)、[LEARNING.md](docs/LEARNING.md)、[src/core/README.md](src/core/README.md) |
| **全链路 / 消息** | [SENDER_RECEPTOR.md](docs/SENDER_RECEPTOR.md)、[E2E_PIPELINE.md](docs/E2E_PIPELINE.md)、[PROTOBUF.md](docs/PROTOBUF.md) |
| **信号与策略** | [signal/README.md](src/core/signal/README.md)、[SIGNAL_TO_ORDER.md](docs/SIGNAL_TO_ORDER.md)、[CONFIG.md](docs/CONFIG.md)、[TRADE_SERVER.md](docs/TRADE_SERVER.md) |
| **回测** | [BACKTEST.md](docs/BACKTEST.md)、[bridge/README.md](src/core/bridge/README.md) |
| **适配器 / SDK** | [ADAPTERS.md](docs/ADAPTERS.md)、[VENDOR_SDK.md](docs/VENDOR_SDK.md) |
| **中间件** | [ZMQ.md](docs/ZMQ.md)、[AMQP.md](docs/AMQP.md) |
| **构建 / 贡献 / 单测** | [CONTRIBUTING.md](docs/CONTRIBUTING.md)、[scripts/README.md](scripts/README.md)、[tests/README.md](tests/README.md) |
| **示例** | [examples/README.md](src/examples/README.md)、[cpp/README.md](src/examples/cpp/README.md) |
| **排错 / 迁移** | [TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)、[PYTHON_MIGRATION.md](docs/PYTHON_MIGRATION.md) |

各专篇文首标注**权威范围**；根 README 以链接为主，避免重复命令块与长表。因子入门可选 [SIGNAL_LEARNING.md](docs/SIGNAL_LEARNING.md)。

**新人最短路径**： [docs/README.md](docs/README.md) §推荐阅读路径，或 [LEARNING.md](docs/LEARNING.md) Phase 0–8。

---

## 开发与贡献

- **构建脚本**：见 [scripts/README.md](scripts/README.md)；贡献约定见 [docs/CONTRIBUTING.md](docs/CONTRIBUTING.md)。
- **单元测试**：见 [tests/README.md](tests/README.md)（`build-ut`、`ploutus_ut`）。
- **命名与风格**：见 [docs/NAMING.md](docs/NAMING.md)。
- **新增 / 升级适配器**：见 [VENDOR_SDK.md](docs/VENDOR_SDK.md)、[ADAPTERS_UPGRADE.md](docs/ADAPTERS_UPGRADE.md)。
- **Python 迁移规划**：见 [PYTHON_MIGRATION.md](docs/PYTHON_MIGRATION.md)。
- **公共头文件 symlink**：`bash scripts/create-include-symlinks.sh`（也可由 CMake `ploutus_ensure_public_include_symlinks()` 自动维护）。

提交前建议在本地跑通 **`bash scripts/build-centos7.sh`** 与 **`ctest -R ploutus_ut`**（见 tests/README）。

---

## 历史说明

- **系统 spdlog** 不再作为日志依赖；默认使用 bundled **`spdlog-1.15.0`** 异步日志。
- 系统包链接仍可通过 `-DPLOUTUS_USE_SYSTEM_LIBS=ON -DPLOUTUS_USE_THIRDPARTY=OFF` 启用。
- **`src/core/fix/`**：已恢复 FIX 消息类型头（`message_i`、`new_order_single_t`、`execution_report_t` 等），供 `pricer/broker_t` 使用；**当前未编入 `ploutus_core`**（`broker_t.cpp`、`signal_tester_t.cpp` 亦不在 `src/core/CMakeLists.txt` 中）。主链路仍走 Protobuf `msg_t` + Signal Server / Trade Server。
- 单测 vendored **`fakeit.hpp`** 使用 FakeIt + Catch2 v1.x（GCC/Clang）。
