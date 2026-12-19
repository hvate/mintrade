# ZeroMQ 与 ploutus 行情中继

本文说明 ploutus 如何通过 ZeroMQ 将 CTP / 录播 tick 等行情源转发到客户端（`zmqsvr.py` / `zmqmd.py` 或 C++ `demo_zmqsvr` / `demo_zmqmd`），并详解 **`zmq::md_exchange_t` 客户端** 的构造与订阅流程。

## 在 ploutus 中的用途

- **发布端**（`demo_zmqsvr` / `zmqsvr.py`）：上游 `MdReplayer` 或 `ctp::md_exchange_t` → `zmq::md_server_t` → ZMQ **双端点**（pub + svr）。
- **订阅端**（`demo_zmqmd` / `zmqmd.py`）：`zmq::md_exchange_t` 连同一对地址 → `tick_dumper_t` 等写入本地库。
- **实现位置**：`src/middleware/zmq/`（`channel_t`、`md_server_t`、`md_exchange_t`），链接 **libzmq**（系统 `zeromq-devel` 或工程内 thirdparty）。
- **消息体**：统一 Protobuf（`market_data_t`、`subscription_t`），与 AMQP 中间件共用同一套 `ploutus::protobuf::msg_t` 语义，见 [PROTOBUF.md](PROTOBUF.md)。

---

## 整体架构

与 RabbitMQ 的「单 broker + exchange/routing key」不同，ZMQ 行情使用 **两个独立 socket 地址**，分别承载 **数据面**（PUB/SUB 广播 tick）与 **控制面**（PUSH/PULL 订阅合约名）。

```mermaid
flowchart LR
    subgraph upstream["上游行情"]
        CTP["ctp::md_exchange_t<br/>（zmqsvr.py / demo_zmqsvr_ctp）"]
        Replay["md_replayer_t<br/>（demo_zmqsvr）"]
    end

    subgraph server["zmq::md_server_t（发布端 bind）"]
        PULL["PULLER @ SVR_ADDR<br/>收 SUBSCRIBE_REQ"]
        PUB["PUBLISHER @ PUB_ADDR<br/>发 MARKET_DATA"]
        PULL -->|"SUB_MKT → 上游"| upstream
        upstream -->|"PUB_MKT / ACK_MKT"| PUB
    end

    subgraph client["zmq::md_exchange_t（订阅端 connect）"]
        PUSH["PUSHER @ SVR_ADDR<br/>发 SUBSCRIBE_REQ"]
        SUB["SUBSCRIBER @ PUB_ADDR<br/>收 MARKET_DATA"]
        Pool["dist_thread_pool × N（默认按 CPU 核数；按 contract.type 固定 worker）"]
        SUB --> Pool
    end

    subgraph sink["落盘 / 策略"]
        Dumper["tick_dumper_t / prc.TickDumper"]
    end

    CTP --> server
    Replay --> server
    PUSH --> PULL
    PUB --> SUB
    Pool --> Dumper
```

数据流一句话：**客户端 PUSH 合约名 → 服务端 PULL 去重后向上游 SUB_MKT → 上游 PUB_MKT 经服务端 PUB 广播 → 客户端 SUB 解析 protobuf → 线程池路由到 receptor（TickDumper）**。

---

## Socket 角色与地址

### 默认地址（`zmqaddr.py`）

[`src/examples/python/live/zmqaddr.py`](../src/examples/python/live/zmqaddr.py) 定义两个常量，C++ demo 与 Python 示例共用同一命名：

| 常量 | 默认 | 环境变量 | 说明 |
|------|------|----------|------|
| `PUB_ADDR` | `ipc://zmq_pub` | `PLOUTUS_ZMQ_PUB_ADDR` | **行情广播**：服务端 `ZMQ_PUB` bind，客户端 `ZMQ_SUB` connect |
| `SVR_ADDR` | `ipc://zmq_svr` | `PLOUTUS_ZMQ_SVR_ADDR` | **订阅控制**：服务端 `ZMQ_PULL` bind，客户端 `ZMQ_PUSH` connect |

`PUB_ADDR` / `SVR_ADDR` 仅是 ploutus 示例里的变量名；在 C++ 中对应 `md_server_t(svr_addr, pub_addr, …)` 与 `md_exchange_t(pub_addr, svr_addr)` 的构造参数顺序（注意 **pub/svr 顺序在 server 与 client 构造函数中不同**）。

### IPC vs TCP

| 方案 | 示例 | 适用 |
|------|------|------|
| **IPC**（默认） | `ipc://zmq_pub` | 同机进程间；ZeroMQ 将 `ipc://` 名映射到 `/tmp` 下 socket 文件 |
| **TCP** | `tcp://127.0.0.1:5555` | 跨主机或需明确端口；发布端 bind、订阅端 connect 同一 host:port |
| **组播**（注释示例） | `epgm://enp0s3;239.192.1.1:5555` | `zmqaddr.py` 中已注释，需自行改地址并保证网卡名正确 |

**规则**：发布端与订阅端的 `PUB_ADDR`、`SVR_ADDR` 必须 **完全一致**；先启动 bind 方（`ZmqSvr` / `demo_zmqsvr`），再启动 connect 方（`ZmqMd` / `demo_zmqmd`）。

### 各 socket 在代码中的映射

[`channel_t.cpp`](../src/middleware/zmq/channel_t.cpp) 将 `channel_t::mode_t` 映射为 libzmq 类型：

| `channel_t::mode_t` | libzmq | 服务端 (`is_svr=true`) | 客户端 (`is_svr=false`) |
|---------------------|--------|------------------------|-------------------------|
| `PUBLISHER` | `ZMQ_PUB` | `zmq_bind` @ `PUB_ADDR` | （客户端不用 PUB） |
| `SUBSCRIBER` | `ZMQ_SUB` | — | `zmq_connect` @ `PUB_ADDR` |
| `PULLER` | `ZMQ_PULL` | `zmq_bind` @ `SVR_ADDR` | — |
| `PUSHER` | `ZMQ_PUSH` | — | `zmq_connect` @ `SVR_ADDR` |

每个 `channel_t` 实例拥有 **独立的 `zmq_ctx`**；PULL/SUB 模式会启动后台 `do_thread` 收包线程。

---

## 消息格式与类型

ZMQ 帧格式（[`msg_t.h`](../src/middleware/zmq/msg_t.h) + [`channel_t.cpp`](../src/middleware/zmq/channel_t.cpp)）：

1. **第 1 帧**：4 字节小端 `zmq::msg_t` 枚举值（`native_to_little_inplace` 后发送）。
2. **第 2 帧**（可选）：payload 字节串。

| `zmq::msg_t` | 值 | 方向 | payload |
|--------------|-----|------|---------|
| `SUBSCRIBE_REQ` | 1 | 客户端 → 服务端 | 合约名字符串（如 `rb1705`） |
| `SUBSCRIBE_RSP` | 2 | 服务端 → 客户端 | `subscription_result_t` 序列化 |
| `MARKET_DATA` | 3 | 服务端 → 客户端 | `market_data_t` 序列化 |

SUB 端通过 `filter(MARKET_DATA)` 设置 `ZMQ_SUBSCRIBE` 前缀过滤，只接收带 `MARKET_DATA` 头的帧。

合约 **level** 路由键（如 `rb1705.1` = L1）由 [`md_t` 枚举](../src/middleware/zmq/msg_t.h) 与 [`md_exchange_t.cpp`](../src/middleware/zmq/md_exchange_t.cpp) 的 `encode_instrs` / `on_recv` 共同决定；与 [PROTOBUF.md](PROTOBUF.md) 中 `SUB_MKT` / `PUB_MKT` 说明一致。

---

## 端到端消息流（逐步）

### 1. 发布端启动

**Python**（[`zmqsvr.py`](../src/examples/python/live/zmqsvr.py)）：

```python
md = mkt.Md(ip=..., broker=..., user=..., password=..., type=mkt.Md.CTP)
svr = mkt.ZmqSvr(md, SVR_ADDR, PUB_ADDR)  # bind PULL + PUB
```

**C++ 录播**（[`demo_zmqsvr.cpp`](../src/examples/cpp/live/demo_zmqsvr.cpp)）：

```cpp
auto md = std::make_shared<md_replayer_t>(replay_files(...));
auto server = std::make_unique<zmq::md_server_t>(svr_addr, pub_addr, md);
```

`md_server_t` 构造时：

- `puller_t`：`PULLER` bind `svr_addr`，等待 `SUBSCRIBE_REQ`。
- `fanout_t`：`PUBLISHER` bind `pub_addr`，作为上游 `receptor_i` 回调，将 `PUB_MKT` → `MARKET_DATA`、`ACK_MKT` → `SUBSCRIBE_RSP`。

### 2. 订阅端建连

**Python**（[`zmqmd.py`](../src/examples/python/live/zmqmd.py)）：

```python
md = mkt.ZmqMd(PUB_ADDR, SVR_ADDR)
time.sleep(1)  # 等待 bind 方就绪，等价于 PLOUTUS_ZMQ_CONNECT_DELAY
```

**C++**（[`demo_zmqmd.cpp`](../src/examples/cpp/live/demo_zmqmd.cpp)）：

```cpp
auto md = std::make_shared<zmq::md_exchange_t>(pub_addr, svr_addr);
// sleep(connect_delay) 后 new_tick_dumper
```

构造 `md_exchange_t` 时 **不会订阅任何合约**，仅：

- `md_subscriber_t`：`SUBSCRIBER` connect `pub_addr`，`filter(MARKET_DATA)`，默认按 CPU 核数启动工作线程。
- `channel_t PUSHER`：connect `svr_addr`。

### 3. 订阅合约

`tick_dumper_t::new_tick_dumper` / `prc.TickDumper` 内部构造 `subscription_t` 并 `sender->send(SUB_MKT, dumper)`：

1. `encode_instrs`：按 `data_type` 生成 receptor 键（如 L1 → `contract.1`）。
2. `md_monitor_t::register_receptor`：挂载回调。
3. `pusher_->send(SUBSCRIBE_REQ, instr)`：PUSH 合约名到服务端。

服务端 `puller_t::on_recv`：去重后 `exchange_->send(SUB_MKT, fanout_)` 向上游订阅。

### 4. Tick 序列化与下发

上游 tick 到达 `fanout_t::recv(PUB_MKT)`：

```cpp
market_data->SerializeToString(&data);
publisher_.send(msg_t::MARKET_DATA, data.c_str(), data.size());
```

### 5. 客户端收包与落盘

`md_subscriber_t::on_recv`：

1. `ParseFromString` → `market_data_t`。
2. 根据 `bid_size` / L2 字段推断 level，组成 `instr = contract + "." + level`。
3. `find_receptors(instr)` → `notify_task(key_of(instr), …)` 到线程池；同一路由键固定到同一 worker，tick 按到达顺序处理。
4. 工作线程：`receptor->recv({ PUB_MKT, market_data })` → `tick_dumper_t` 写入 `FileSysDb`。

```mermaid
sequenceDiagram
    participant Client as ZmqMd / md_exchange_t
    participant Push as PUSHER
    participant Svr as md_server_t
    participant Up as CTP / MdReplayer
    participant Pub as PUBLISHER
    participant Sub as SUBSCRIBER
    participant Pool as 线程池
    participant Dumper as TickDumper

    Client->>Client: 构造（SUB+PUSH connect）
    Note over Client: 尚未订阅合约

    Client->>Dumper: TickDumper(md, db, instr, level)
    Client->>Push: SUBSCRIBE_REQ + 合约名
    Push->>Svr: ZMQ PUSH → PULL
    Svr->>Up: SUB_MKT (subscription_t)
    Up-->>Svr: PUB_MKT (market_data_t)
    Svr->>Pub: SerializeToString
    Pub-->>Sub: MARKET_DATA 帧
    Sub->>Sub: ParseFromString → instr 路由
    Sub->>Pool: notify_task
    Pool->>Dumper: recv(PUB_MKT) → 落盘
```

---

## Python API：`mkt.ZmqSvr` / `mkt.ZmqMd`

定义于 [`src/python/scripts/mkt.py`](../src/python/scripts/mkt.py)，经 `libc_mod.so` 的 C 导出（[`src/python/mkt.cpp`](../src/python/mkt.cpp)）绑定到 C++ 中间件。

### `mkt.ZmqMd(pub_addr, svr_addr)`

| 项目 | 说明 |
|------|------|
| 作用 | ZMQ **订阅端**，等价于 `zmq::md_exchange_t(pub_addr, svr_addr)` |
| 参数 | `pub_addr`：SUB connect 地址；`svr_addr`：PUSH connect 地址 |
| 构造后 | 仅建连 + 收包线程；**需**再调用 `prc.TickDumper(md, db, instr, level)` 才会 PUSH 订阅 |
| 线程数 | C++ 默认 0 = 按 CPU 核数（`resolve_worker_count`；Python 绑定未暴露该参数） |
| 前置条件 | `PLOUTUS_BUILD_ZMQ=ON` 且 `libc_mod` 已链接 `zmq_svr` |

### `mkt.ZmqSvr(market, svr_addr, pub_addr)`

| 项目 | 说明 |
|------|------|
| 作用 | ZMQ **发布端**，包装上游 `Market` + `zmq::md_server_t` |
| 参数 | `market`：上游行情，如 `mkt.Md(..., type=mkt.Md.CTP)` 或录播 Md；`svr_addr` / `pub_addr`：bind 地址 |
| 参数顺序 | **注意**：`(svr_addr, pub_addr)`，与 `ZmqMd(pub, svr)` 顺序相反 |
| 生命周期 | 构造即 bind；进程需保持运行（示例里 `while True: sleep`） |
| 错误 | `market` 非 `Market` 实例 → `ArgumentError`；`md == nullptr` → C++ 侧 `erro` 日志 |

### 典型用法对照

| 角色 | Python | C++ |
|------|--------|-----|
| 发布（CTP） | `zmqsvr.py` | `demo_zmqsvr_ctp.cpp` |
| 发布（录播） | （需自建 MdReplayer 绑定） | `demo_zmqsvr.cpp` |
| 订阅落盘 | `zmqmd.py` | `demo_zmqmd.cpp` |

运行前统一：`bash scripts/run-ploutus.sh` 或 `ploutus_env.setup()`，确保 `LD_LIBRARY_PATH` 含 `build/ploutus` 与 CTP 厂商库（见 [TROUBLESHOOTING.md](TROUBLESHOOTING.md)）。

---

## C++ 类说明

### `channel_t`

[`channel_t.h`](../src/middleware/zmq/channel_t.h) / [`channel_t.cpp`](../src/middleware/zmq/channel_t.cpp)

- 封装单 socket + 可选收包线程；`send(msg_t, buf, len)` 自动加 4 字节小端头。
- `filter` / `unfilter`：SUB 专用，按「头 + payload 前缀」设置 `ZMQ_SUBSCRIBE`。
- 连接失败时 `die_on_error(..., "client construct")` / `"server construct"` 直接退出进程。

### `md_server_t`

[`md_server_t.h`](../src/middleware/zmq/md_server_t.h) / [`md_server_t.cpp`](../src/middleware/zmq/md_server_t.cpp)

- 继承 `ploutus::i::sender_i`，但对外 `send()` **不可调用**——误调时 `PLOUTUS_UNREACHABLE`（`PLOUTUS_LOGE` + `std::terminate`，Debug/Release 均终止）；仅作为 **上游行情的 receptor**（`fanout_t`），订阅由 PULL 收 ZMQ 请求触发。
- 单地址构造 `md_server_t(addr, exchange)` 等价于 pub/svr 同址（一般不用于示例）。
- `puller_t` 维护 `fanout_instrs_` 集合，同一合约名只向上游 SUB 一次。

### `md_exchange_t`

[`md_exchange_t.h`](../src/middleware/zmq/md_exchange_t.h) / [`md_exchange_t.cpp`](../src/middleware/zmq/md_exchange_t.cpp)

- 客户端 `sender_i`：`send(SUB_MKT, receptor)` 注册 receptor 并 PUSH 订阅。
- 双地址构造：`md_exchange_t(sub_addr, svr_addr, threads=0)`（0 = 按 CPU 核数）。
- 内部 `md_subscriber_t` 同时继承 `channel_t`、`dist_thread_pool`、`md_monitor_t`。

---

## `md_exchange_t` 构造流程

`demo_zmqmd.cpp` 中的典型一行：

```cpp
auto md = std::make_shared<zmq::md_exchange_t>(pub_addr, svr_addr);
```

**构造阶段只建连、起线程，不会订阅任何合约。** 订阅在后续 `tick_dumper_t::new_tick_dumper(md, ...)` 里通过 `md->send(SUB_MKT, ...)` 触发。

```mermaid
flowchart TD
    A["make_shared&lt;md_exchange_t&gt;(pub_addr, svr_addr)"] --> B["md_exchange_t 构造<br/>threads 默认 0 = 按核数"]
    B --> C["impl_ = new exchange_imp_t"]

    C --> D["md_subscriber_t(pub_addr)"]
    C --> E["channel_t PUSHER(svr_addr)"]

    subgraph SUB["行情接收 SUB → pub_addr"]
        D --> D1["zmq_ctx_new → ZMQ_SUB"]
        D1 --> D2["zmq_connect(pub_addr)"]
        D2 --> D3["filter(MARKET_DATA)"]
        D3 --> D4["启动 recv 线程 do_thread"]
        D4 --> D5["dist_thread_pool spawn × N"]
    end

    subgraph PUSH["订阅控制 PUSH → svr_addr"]
        E --> E1["zmq_ctx_new → ZMQ_PUSH"]
        E1 --> E2["zmq_connect(svr_addr)"]
    end

    C --> F["返回 shared_ptr<br/>尚未 SUB 任何合约"]
```

---

## 构建前提

根目录 [`CMakeLists.txt`](../CMakeLists.txt)：

```cmake
option(PLOUTUS_BUILD_ZMQ "Build ZeroMQ market-data server" ON)
```

| 项 | 说明 |
|----|------|
| 默认 | **ON**（`scripts/build-centos7.sh` / `build-minimal.sh` 亦为 ON） |
| 依赖 | **libzmq**（默认 `thirdparty/zeromq-4.1.6`；可选 `zeromq-devel`），由 [`cmake/PloutusThirdparty.cmake`](../cmake/PloutusThirdparty.cmake) 探测 |
| 探测顺序 | 1) thirdparty 内 `libzmq` target；2) `pkg-config libzmq`；3) `find_library(zmq)` |
| 找不到时 | CMake `WARNING "ZeroMQ not found — disabling PLOUTUS_BUILD_ZMQ"`，不编译 `src/middleware/zmq/` |
| 产物 | 静态库 `zmq_svr`（[`src/middleware/zmq/CMakeLists.txt`](../src/middleware/zmq/CMakeLists.txt)）；链入 `libc_mod.so`（[`src/python/CMakeLists.txt`](../src/python/CMakeLists.txt)） |
| C++ demo | `demo_zmqsvr`、`demo_zmqmd`、`demo_zmqsvr_ctp`（需 `PLOUTUS_BUILD_CPP_EXAMPLES=ON`） |

CentOS 7：默认 vendored（`build-centos7.sh` 自动 `fetch-vendor`）；改回系统包时 `sudo yum install -y zeromq-devel`（或 `scripts/bootstrap-centos7.sh`）并 `-DPLOUTUS_USE_SYSTEM_LIBS=ON -DPLOUTUS_USE_THIRDPARTY=OFF`。

### `build-replay.sh` 与 ZMQ

[`scripts/build-replay.sh`](../scripts/build-replay.sh) 为回放/回测专用，**显式** `-DPLOUTUS_BUILD_ZMQ=OFF`（同时关闭 AMQP），**不会**编译 `demo_zmqmd` / `demo_zmqsvr` 等中间件 demo。需要 ZMQ 时：

```bash
# 方式 A：完整构建（推荐）
bash scripts/build-centos7.sh

# 方式 B：在 replay 脚本上强制打开 ZMQ
bash scripts/build-replay.sh -DPLOUTUS_BUILD_ZMQ=ON
cmake --build build --target demo_zmqsvr demo_zmqmd -j
```

模块索引见 [MODULES.md](MODULES.md) § middleware。

---

## 双终端运行手册

**规则**：先启动 **bind 方**（`demo_zmqsvr` / `demo_zmqsvr_ctp` / `zmqsvr.py`），再启动 **connect 方**（`demo_zmqmd` / `zmqmd.py`）。两端的 `PUB_ADDR`、`SVR_ADDR` 必须完全一致。

### 前置

1. 已完成构建且 `PLOUTUS_BUILD_ZMQ=ON`（`cmake -L build | grep PLOUTUS_BUILD_ZMQ`）。`build-replay.sh` 默认 **OFF**，须 `-DPLOUTUS_BUILD_ZMQ=ON` 后 `cmake --build build --target demo_zmqsvr demo_zmqmd -j`（或 `cpp_demos`）。
2. CTP 发布端另需 `PLOUTUS_BUILD_CTP=ON` 与 CTP SDK（`demo_zmqsvr_ctp`）。
3. 订阅端合约列表：默认 `config/instrs.txt`，或 `export PLOUTUS_INSTRS_FILE=/path/to/instrs.txt`（**须 export**）。
4. C++ demo 路径解析（`demo_common.hpp`）：可从仓库根或 `build/ploutus/` 运行；相对路径按 cwd → 仓库根 → 可执行文件目录解析；`instrs.txt` 可回退 `build/ploutus/instrs.txt`。`PLOUTUS_CONFIG_DIR` 默认仓库根 `config/`，一般不用设；**勿设为 `build/ploutus`**。
5. 录播发布端需要 tick 文件（见 [CI_REPLAY.md](CI_REPLAY.md)）；默认 `rb20161111.new`，可用 `PLOUTUS_REPLAY_FILE` 覆盖。

### 落盘输出

`demo_zmqmd` / `zmqmd.py` 将 tick 写入 **`PLOUTUS_ZMQ_DB/<YYYYMMDD>/`**（默认 **`zmq_futures/YYYYMMDD`**）。C++ `demo_zmqmd` 在未设置 `PLOUTUS_TRADING_DAY` 时，目录名为**本地当天**；可用 `export PLOUTUS_TRADING_DAY=20161111` 固定日期。路径相对**进程 cwd**（从 `build/ploutus/` 运行时落盘在 `build/ploutus/zmq_futures/` 或上级，取决于 cwd）。

### Python（CTP 上游，与生产路径一致）

```bash
# 终端 1 — 发布：CTP Md → ZmqSvr
bash scripts/run-ploutus.sh python2 src/examples/python/live/zmqsvr.py

# 终端 2 — 订阅：ZmqMd → TickDumper → zmq_futures/<day>/
bash scripts/run-ploutus.sh python2 src/examples/python/live/zmqmd.py
```

修改连接地址：编辑 [`zmqaddr.py`](../src/examples/python/live/zmqaddr.py) 或导出 `PLOUTUS_ZMQ_PUB_ADDR` / `PLOUTUS_ZMQ_SVR_ADDR`。  
修改 CTP 参数：编辑 `zmqsvr.py` 中 `mkt.Md(...)`（勿提交真实密码）。

### C++（录播上游，无需 CTP）

**仓库根目录**：

```bash
# 可选：生成录播小样
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py

# 终端 1
build/ploutus/demo_zmqsvr

# 终端 2（默认 sleep 1s 再订阅）
build/ploutus/demo_zmqmd
```

**从 `build/ploutus/`**（无需 `PLOUTUS_CONFIG_DIR`）：

```bash
cd build/ploutus
./demo_zmqsvr    # 终端 1
./demo_zmqmd     # 终端 2
```

### C++（CTP 上游）

须 **`PLOUTUS_CTP_CONFIG`**（JSON，见 [`ctp_config.example.json`](../config/ctp_config.example.json)）或 **`PLOUTUS_CTP_MD_*`** 环境变量（均须 `export`）。

**仓库根目录**：

```bash
export PLOUTUS_CTP_CONFIG=$PWD/my_ctp_md.json   # 或 PLOUTUS_CTP_MD_IP / BROKER / USER / PASSWORD
build/ploutus/demo_zmqsvr_ctp   # 终端 1
build/ploutus/demo_zmqmd         # 终端 2
```

**从 `build/ploutus/`**：

```bash
export PLOUTUS_CTP_CONFIG=/path/to/my_ctp_md.json
cd build/ploutus && ./demo_zmqsvr_ctp   # 终端 1
./demo_zmqmd                             # 终端 2
```

也可用 `bash scripts/run-ploutus.sh build/ploutus/demo_*` 解决 `libstdc++` 问题（见 [TROUBLESHOOTING.md](TROUBLESHOOTING.md)）。

详见 [src/examples/cpp/README.md](../src/examples/cpp/README.md)、[ADAPTERS.md](ADAPTERS.md)（CTP Md 能力）。

---

## 环境变量

| 变量 | 默认 | 说明 |
|------|------|------|
| `PLOUTUS_ZMQ_PUB_ADDR` | `ipc://zmq_pub` | 行情 PUB/SUB |
| `PLOUTUS_ZMQ_SVR_ADDR` | `ipc://zmq_svr` | 订阅 PUSH/PULL |
| `PLOUTUS_ZMQ_CONNECT_DELAY` | `1` | 客户端建连后等待秒数（`demo_zmqmd`） |
| `PLOUTUS_ZMQ_DB` | `zmq_futures` | TickDumper 落盘根目录；写入 `<db>/<YYYYMMDD>/` |
| `PLOUTUS_TRADING_DAY` | C++ `demo_zmqmd`：本地当天 | 落盘子目录名；`demo_zmqsvr` 默认 `20161111`（录播文件名） |
| `PLOUTUS_CONFIG_DIR` | 仓库根 `config/` | 含 `instrs.txt`；**勿**设为 `build/ploutus` |
| `PLOUTUS_INSTRS_FILE` | `<config>/instrs.txt` | 订阅合约列表；**须 `export` 或命令前内联** |
| `PLOUTUS_DUMP_LEVEL` | `1` | L1 snapshot（见 `md_t::L1_SNAPSHOT`） |
| `PLOUTUS_REPLAY_FILE` | `rb<day>.new` | `demo_zmqsvr` 录播 tick 路径 |
| `PLOUTUS_REPLAY_PASSES` | `0`（即默认 10000 遍） | `demo_zmqsvr` 录播循环次数 |
| `PLOUTUS_STATUS_INTERVAL` | `60` | demo 心跳打印间隔（秒） |
| `PLOUTUS_FLAT_WAIT` | `30` | demo_ctp_live：策略都停下后等收盘平仓走完的最长秒数，超时仍有持仓或挂单的打 ERROR；`0` 不等 |
| `PLOUTUS_CTP_CONFIG` | — | CTP JSON（`demo_zmqsvr_ctp`；见 `ctp_config.example.json`） |
| `PLOUTUS_CTP_MD_IP` / `BROKER` / `USER` / `PASSWORD` | — | 无 JSON 时的 CTP Md 连接参数 |

---

## ZMQ vs AMQP 对照

简要对比 ploutus 两套中间件；AMQP 细节见 [AMQP.md](AMQP.md)。

| 维度 | ZeroMQ（本文） | RabbitMQ / AMQP |
|------|----------------|-----------------|
| 外部依赖 | 仅 libzmq，无 broker 进程 | 需运行 `rabbitmq-server` |
| 连接模型 | 双地址 PUB/SUB + PUSH/PULL | 单 broker host:5672 + exchange/routing |
| 构建开关 | `PLOUTUS_BUILD_ZMQ` | `PLOUTUS_BUILD_AMQP` |
| Python 发布/订阅 | `ZmqSvr` / `ZmqMd` | `AmqSvr` / `AmqMd` |
| 示例脚本 | `zmqsvr.py`, `zmqmd.py` | `amqsvr.py`, `amqmd.py` |
| 消息体 | 相同 Protobuf（`market_data_t` 等） | 相同 |
| replay 构建 | `build-replay.sh` 默认 **OFF** | 同左 |
| 适用场景 | 低延迟同机/局域网 fan-out | 需持久化、路由、运维生态 |

---

## 常见错误与排错

| 现象 | 可能原因 | 处理 |
|------|----------|------|
| 客户端无 tick | 服务端未启动或地址不一致 | 先起 `demo_zmqsvr` / `zmqsvr.py`；核对 `PUB_ADDR`/`SVR_ADDR` 与 `zmqaddr.py` |
| 订阅后仍无数据 | `instrs.txt` 合约与 tick 中 `contract` 不一致 | 对齐录播合约（如 `rb1705`）；检查 `PLOUTUS_DUMP_LEVEL` |
| `Missing instrs file` | `PLOUTUS_CONFIG_DIR` 指向错误目录 | 不设（默认 `config/`）或设为含 `instrs.txt` 的目录；**勿用** `build/ploutus`；或 `export PLOUTUS_INSTRS_FILE=...` |
| `CTP Md config error` | 未配置 CTP | `export PLOUTUS_CTP_CONFIG=...` 或完整 `PLOUTUS_CTP_MD_*`（须 `export`） |
| 环境变量未生效 | 未 export | 使用 `export VAR=value` 或 `VAR=value command` |
| `Missing tick replay file` | 无录播文件 | 运行 `generate_replay_sample.py` 或 `export PLOUTUS_REPLAY_FILE=...` |
| `client construct` 失败 / 立刻退出 | IPC 路径权限、服务端未 bind、地址被占用 | 检查 `/tmp` 下 stale socket；改用 `tcp://127.0.0.1:PORT`；确保先启动发布端 |
| CMake 无 ZMQ target | `PLOUTUS_BUILD_ZMQ=OFF` 或未找到 libzmq | `yum install zeromq-devel` 或启用 thirdparty；重建 `-DPLOUTUS_BUILD_ZMQ=ON` |
| `demo_zmq*` 不存在 | 用了 `build-replay.sh` 且未打开 ZMQ | 见上文「build-replay.sh 与 ZMQ」 |
| 段错误 / `GLIBCXX_* not found` | 未用 `run-ploutus.sh`、系统 libstdc++ 过旧 | `bash scripts/run-ploutus.sh ...`（见 [TROUBLESHOOTING.md](TROUBLESHOOTING.md)） |
| `libc_mod.so not found` | 未构建或未设置路径 | `bash scripts/build-centos7.sh`；`source scripts/run-ploutus.sh` |
| CTP 相关 segfault | CTP 未编入、`LD_LIBRARY_PATH` 缺厂商 `.so` | `PLOUTUS_BUILD_CTP=ON`；`run-ploutus.sh` / `PLOUTUS_CTP_LIB`（[ADAPTERS.md](ADAPTERS.md)、[VENDOR_SDK.md](VENDOR_SDK.md)） |
| `new_zmq_svr: market handle is null` | 传入空 Md | 先构造有效 `mkt.Md(...)` 再 `ZmqSvr` |
| Python import 失败 | 用了系统旧 `site-packages/ploutus` | 仅用 `run-ploutus.sh` 注入的 `build/ploutus` |

IPC 地址冲突时，可删除 `/tmp/zmq_pub` 与 `/tmp/zmq_svr`（或当前 ZeroMQ 版本实际创建的路径）后重启发布端。

---

## 相关文档

| 主题 | 文档 / 路径 |
|------|-------------|
| **AMQP 对照** | [AMQP.md](AMQP.md) |
| **通信模型** | [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md) |
| **Protobuf 消息** | [PROTOBUF.md](PROTOBUF.md) |
| **适配器矩阵** | [ADAPTERS.md](ADAPTERS.md) |
| **示例索引** | [src/examples/README.md](../src/examples/README.md)、[src/examples/cpp/README.md](../src/examples/cpp/README.md) |
| **排错** | [TROUBLESHOOTING.md](TROUBLESHOOTING.md) |
| **构建脚本** | [scripts/README.md](../scripts/README.md) |
| **文档总索引** | [docs/README.md](README.md) |

源码：`src/middleware/zmq/`（`channel_t`、`md_server_t`、`md_exchange_t`）；Python 绑定 `src/python/scripts/mkt.py`。
