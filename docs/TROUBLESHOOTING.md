# 常见问题与排错（TROUBLESHOOTING）

> **本文件是构建/运行排错的权威说明**（含流程图、第三方依赖、CXXABI、libpcap、拒单、回测 PnL=0）。根 [README.md](../README.md) §常见问题仅保留入口链接。

CentOS 7 / CMake / Python 2.7 环境下 ploutus 的**高频问题**速查。脚本说明见 [scripts/README.md](../scripts/README.md)；SDK 见 [VENDOR_SDK.md](VENDOR_SDK.md)。

---

## 快速诊断流程

```mermaid
flowchart TD
    A[出问题] --> B{编译还是运行?}
    B -->|编译| C[cmake 日志有 Skipping adapter?]
    B -->|运行| D[用 run-ploutus.sh 了吗?]
    C -->|是| E[VENDOR_SDK: 补 SDK 或 -DPLOUTUS_BUILD_*=OFF]
    C -->|否| F[查链接错误 / devtoolset-10]
    D -->|否| G[bash scripts/run-ploutus.sh ...]
    D -->|是| H{CXXABI / libpcap / nullptr?}
    H --> I[见下文对应小节]
```

---

## 构建阶段

### 跑脚本报 `$'\r': 未找到命令` / `set: pipefail: 无效的选项名`

脚本是 Windows 换行（CRLF）：多半是在 Windows 上用 `core.autocrlf=true` 检出后拷到 Linux。仓库里的 `.sh` 都是 LF，`.gitattributes` 也规定了 `*.sh` 一律按 LF 检出。已经拷过来的，在仓库根目录把脚本的 `\r` 去掉再跑（脚本用 bash 跑，不要用 `sh`）：

```bash
find . -type f -name '*.sh' -exec sed -i 's/\r$//' {} +
bash thirdparty/fetch-vendor.sh --required
```

以后直接在 Linux 上 `git clone`，或在 Windows 上设 `git config --global core.autocrlf input` 再检出。

### `include/ploutus/<模块> exists but is not a symlink` / `lib<名字>.so is a N-byte file, not a symlink`

`include/ploutus/*` 和 CTP 的 `lib/libthost*.so`、`libLinuxDataCollect.so` 在仓库里是符号链接（共 23 个）。在 Windows 上检出（`core.symlinks=false`）后它们变成内容为目标路径的小文本文件，拷到 Linux 还是文本文件。在仓库根目录让 git 按符号链接重新检出这 23 个文件（删掉的只是这些占位文本文件，`checkout` 马上按链接重建）：

```bash
git config core.symlinks true
git ls-files -s | awk '$1=="120000"{print $4}' > /tmp/ploutus_links.txt
xargs rm -f < /tmp/ploutus_links.txt
xargs git checkout -- < /tmp/ploutus_links.txt
ls -l include/ploutus/time src/adapters/ctp/v6.3.15/lib/
```

`ls -l` 里看到 `time -> ../../src/core/time`、`libthosttraderapi_se.so -> thosttraderapi_se.so` 这样的箭头就对了。Windows 检出的副本换行也是 CRLF（见上一节），最省事的是直接在 Linux 上重新 `git clone`，再把本地的 `config/*.json` 拷过去。

### `Skipping <name> adapter: vendor SDK missing`

| 原因 | 处理 |
|------|------|
| `src/adapters/<name>/<版本>/lib/` 缺 `.so` 或路径与 CMake `VENDOR_LIBS` 不一致 | 按 [VENDOR_SDK.md](VENDOR_SDK.md) 放置 SDK；核对 `*VER` |
| 故意不需要该柜台 | `-DPLOUTUS_BUILD_<NAME>=OFF` 或 `build-minimal.sh` / `build-replay.sh` |
| CI 无 SDK | **预期行为**；本地有 SDK 才会链接 |

配置阶段 skip **不是**编译失败；但若 Python 仍用该 `mkt.Td.XXX` type，运行时会得 **`nullptr`**（见下文）。

### `ERROR: BUILD_DIR resolves to nested build/build/`

在 `build/` 子目录里设置了 `BUILD_DIR=build`。应在**仓库根**执行：

```bash
cd /path/to/mintrade
bash scripts/build-centos7.sh
# 或 BUILD_DIR=/path/to/mintrade/build bash scripts/build-centos7.sh
```

### CMake 版本不足

CentOS 7 自带 `cmake3` 为 3.17，ploutus 需要 **CMake ≥ 3.22**（vendored rabbitmq-c 等）。`bootstrap-centos7.sh` 会通过 pip 安装 `cmake>=3.22`；也可手动安装新版 cmake 二进制，并确认 `cmake --version` 满足要求。

### C++17 / 编译器过旧

需 **devtoolset-10**（GCC 10）。安装：`sudo bash scripts/bootstrap-centos7.sh`，然后：

```bash
scl enable devtoolset-10 bash
bash scripts/build-centos7.sh
```

若仅有 devtoolset-7，脚本会警告且可能 C++17 编译失败。

### 找不到 simdjson / zeromq 等库

**simdjson** 始终 bundled（不用系统包）：CMake 报 `thirdparty/simdjson-5.4.1/simdjson.h` 缺失时，运行 `bash thirdparty/fetch-vendor.sh --simdjson-only`（或 `--required`，连同 spdlog 一起拉）后重新配置。不再需要 `jsoncpp-devel`。

**zeromq / rabbitmq-c** 默认 vendored：`bash scripts/build-centos7.sh` 会自动 `fetch-vendor` 缺失树；若改回系统包，安装对应 `-devel` 并 `-DPLOUTUS_USE_SYSTEM_LIBS=ON -DPLOUTUS_USE_THIRDPARTY=OFF`。

### 找不到 bundled spdlog

spdlog **始终 bundled**（不用系统 `spdlog-devel`）。运行 `bash thirdparty/fetch-vendor.sh --spdlog-only`，然后重新配置构建。

### 清理构建目录

切换工具链或 CMake 选项后建议完全重编：

```bash
rm -rf build
scl enable devtoolset-10 bash
bash scripts/build-centos7.sh
```

与 [README § 快速开始](../README.md#centos-7-快速开始) 相同；删 `build/` 后重跑脚本即可，无需手动保留 CMake 缓存。

### CTP 链接找不到 `thostmduserapi_se` / `-lthost*`

CTP SDK 的 `thostmduserapi_se.so` / `thosttraderapi_se.so` **无 `lib` 前缀**。CMake 在配置阶段会在 `src/adapters/ctp/v6.3.15/lib/` 自动创建 `libthost*.so` 符号链接。

1. 确认 `src/adapters/ctp/v6.3.15/lib/` 下三个 `.so` 齐全。  
2. 仍失败则 `rm -rf build` 后重跑 `bash scripts/build-centos7.sh`。  
3. 见 [ADAPTERS_UPGRADE.md](ADAPTERS_UPGRADE.md) 自检清单。

### C++ vendor demo 链接报 `GLIBCXX_3.4.21` / `dlopen` / `uuid_generate`

厂商预编译 `.so`（ustpl2、gxmd 等）在 **链接阶段** 需要 devtoolset 的 `libstdc++.so.6`。`ploutus_set_cpp_demo_vendor` 与 `ploutus_link_vendor_so`（见 `cmake/PloutusCommon.cmake`）已自动处理；请用 devtoolset-10 编译：

```bash
scl enable devtoolset-10 bash
bash scripts/build-centos7.sh -DPLOUTUS_BUILD_CPP_EXAMPLES=ON
cmake --build build --target demo_md_l2_dump -j
```

运行 C++ demo 时仍建议 `bash scripts/run-ploutus.sh build/bin/demo_*`（见上文 libstdc++ 小节）。

### 启用 gxl2p 后链接或运行报 libpcap

见 [§ libpcap.so.0.8](#libpcapso08gxl2p)。

---

## 运行阶段（Python / libc_mod.so）

### `libc_mod.so: cannot open shared object` / 找不到 `build/ploutus`

未构建或 `PLOUTUS_HOME` 指错：

```bash
bash scripts/build-centos7.sh
bash scripts/run-ploutus.sh python2 -c "from ploutus import c_mod; print('ok')"
```

### `CXXABI_1.3.11` / `GLIBCXX_3.4.21` / libstdc++ 版本不对

`libc_mod.so` 由 **devtoolset-10** 的 GCC 链接，运行时需要 devtoolset 的 `libstdc++.so.6`。推荐：

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/replay.py
# 或先 source 再手动运行：
# source scripts/run-ploutus.sh && python2 src/examples/python/backtest/replay.py
```

`run-ploutus.sh` 会启用 devtoolset-10（若已安装）、将 `build/ploutus`（或 `PLOUTUS_HOME`）与 devtoolset 的 lib 目录加入 `LD_LIBRARY_PATH`。勿仅用 `export PYTHONPATH=build/ploutus` 而忽略动态库路径。

### Segfault / 无 Python 异常但进程崩溃

| 常见原因 | 处理 |
|----------|------|
| `mkt.Td` / `mkt.Md` 为 **NULL**（适配器未编入） | 看构建日志 `Skipping`；CTP 用 `build-minimal.sh` + SDK；**Md** 会 `_require_handle` 抛错，**Td 不会** |
| 混用系统旧版 `site-packages/ploutus` | 只用 `build/ploutus` + `run-ploutus.sh` |
| CTP 厂商 `.so` 未在 `LD_LIBRARY_PATH` | `run-ploutus.sh` 或 `ploutus_env.setup()` |
| **退出时**偶发崩溃（脚本 / demo 已经打完汇总） | Ts 工作线程、FAST 执行线程或行情线程在进程退出时还在跑，碰到已析构的全局配置。把 Md / Td / Ss / Ts / 策略登记到 `mkt.Engine`（C++ 用 `runtime::engine_t`），结束前先 `ts.wait_idle()` 再 `engine.shutdown()`；Python 忘了调时 `atexit` 会兜底关停。见 [TRADE_SERVER.md](TRADE_SERVER.md)「关停」 |

日志关键词：`MD adapter not built`、`TD adapter not built`、`fail_td`；退出时看 `[engine] shutdown done`、`order dropped after shutdown`。

### `ImportError: No module named ploutus`

```bash
export PYTHONPATH="$(pwd)/build/ploutus:${PYTHONPATH}"
# 或 cd build && python2 setup.py install --force
```

仍须配合 `run-ploutus.sh` 解决 `.so` 依赖。

---

## 适配器与 QUERY

### 查询无响应 / REM 上 abort

各 TD 对 `query_order_t.kind` 支持不同；**CTP 最全**；**XTP** 已实现 Pos·Cap·Ord，Comm/Depth 等须换柜台或 Md。见 [VENDOR_SDK.md § 查询](VENDOR_SDK.md#查询query_t与持仓--资金)。

### Ts 启动后持仓仍为 0

- 真实 Td 会 `init_query`：先 `POSITION`，`POS_STS` 后再链式查资金；**TdRander** 跳过。  
- `succeed=true` 后占槽，重复成功回报忽略；失败不占槽可重试。  
- `risk.conf` 已灌仓时 `on_position` 跳过柜台叠加。  
- 手动：`QueryDumper.query_position()`；或 `ts.reload_position()` 后重查。

---

## 策略 / 回测

### 回放无 tick / 文件找不到

完整步骤见 [CI_REPLAY.md](CI_REPLAY.md)。快速：

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py
# 或设置 PLOUTUS_REPLAY_DIR / PLOUTUS_REPLAY_FILE
```

录播 `contract` 须与 [CONFIG.md](CONFIG.md) 中 `symbol_list.conf` 一致（示例为 `rb1705`）。

### 回测 PnL=0 / 全部拒单

常见原因：[CONFIG.md](CONFIG.md) / [BACKTEST.md](BACKTEST.md) — `risk.conf` 缺 `default_max_size` / `max_net_size`（默认 **0** → `EXCEED_MAX_POS`）；`strategy_info.signals` 键与 `signals.conf` 不一致；tick 不在 `trading_hours` 内。

实盘中突然全部拒单，先看拒单的 `reason`（[PROTOBUF.md](PROTOBUF.md) 有全表）：

| reason | 查什么 |
|--------|--------|
| `TD_DISCONNECTED` | 柜台断线或在重连登录：`grep 'Td not logged in\|Td logged in\|front disconnected' trade.log`。重新登录后自动恢复（REM 不会重连，要重启） |
| `TRADING_HALTED` | 人工 `halt_trading` 或当日亏损熔断：`grep 'trading halted' trade.log` 看 `reason=`；恢复见 [TRADE_SERVER.md § 账户级关卡](TRADE_SERVER.md#账户级关卡) |
| `EXCEED_ORDER_LIMIT` / `EXCEED_CANCEL_LIMIT` | 该合约本交易日报单 / 撤单笔数到了 `risk.conf` 的上限：`grep 'rejected by account guard' trade.log` 看 `orders=` `cancels=`。计数按订单流水在重启后接着算，换交易日（新流水文件）才清零 |

### 日志里出现 `[alert]` / 告警文件有新行

每条告警一行：`[alert] <级别> source=<来源> code=<告警码> suppressed=<被压掉的次数> <说明>`；设了 `PLOUTUS_ALERT_FILE` 时同一条也按 JSON 追加到该文件。全部告警码和处理办法见 [monitor/README.md](../src/core/monitor/README.md)，常见的：

| code | 查什么 |
|------|--------|
| `td_disconnected` / `trading_halted` | 同上表 `TD_DISCONNECTED` / `TRADING_HALTED` |
| `position_mismatch` | 盘中查持仓连续两次和 Ts 账本对不上：说明里列了合约和双方多空手数。先看是否有别的程序在同一账户下单（Ts 不知道的成交），再看 `[position_check]` 日志；确认柜台为准后可 `reload_position()` |
| `margin_mismatch` / `headroom_shortfall` | 资金对账：本地算的占用保证金和柜台差太多，或本地余量比柜台可用资金还多；查 `risk.conf` 保证金率和 `total_margin` |
| `order_unresolved` | 有单结果不明（发单 / 撤单后柜台没回、查不到），Ts 一直在查；用 `unresolved_orders()` 看是哪些，必要时 `force_complete_order` |
| `md_source_silent` / `md_disconnected` | 行情源没数据或断线；主备切换见 [exchange/README.md](../src/core/exchange/README.md) |
| `md_login_failed` / `md_login_gave_up` | 行情前置连着但登录没成：`grep '\[ftdc_md\] login' trade.log` 看 `cause`（`rejected` 被拒，`code` 是柜台错误码；`not_sent` 请求没发出去；`no_answer` 10 秒没应答）。模板按 2、4、8 秒重试 3 次，还不成报 `md_login_gave_up` 后不再发，等 API 下次重连从头再来；前置一直连着就要查原因后重启进程 |
| `strategy_queue_full` | 策略事件线程处理不过来，Ts / Ss 在等它腾格子：看策略是否卡住、必要时加大 `strategy_engine_config_t::capacity`（默认 4096 格） |

同一来源同一告警码 5 秒内只送一次，`suppressed` 是这段时间被压掉的次数。

### `Strategy` / conf 加载失败

确认四 conf 已通过 `conf.add("signal"|"symbol"|"strategy"|"risk", ...)` 注册；路径用 `ploutus_env.config_path(...)`。

---

## 中间件

### ZMQ / AMQP demo 编不过

`build-replay.sh` 默认 **关闭** ZMQ/AMQP。需要时：

```bash
bash scripts/build-centos7.sh -DPLOUTUS_BUILD_ZMQ=ON -DPLOUTUS_BUILD_AMQP=ON
```

见 [ZMQ.md](ZMQ.md)、[AMQP.md](AMQP.md)。

### RabbitMQ 连接失败

本机需运行 RabbitMQ 服务；`amqsvr.py` / `amqmd.py` 地址与凭证需与部署一致。

---

## libpcap.so.0.8（gxl2p）

部分厂商库硬编码旧 soname **`libpcap.so.0.8`**。`sudo bash scripts/bootstrap-centos7.sh` 会安装 **`libpcap`** 并运行 **`scripts/fix-libpcap-soname.sh`**（系统 `/lib64` 与 `build/ploutus/` 本地 symlink）。

```bash
bash scripts/check-libpcap.sh
sudo bash scripts/fix-libpcap-soname.sh
# 或
bash scripts/check-libpcap.sh --fix
```

**不要**在 git 仓库内提交 libpcap symlink。

---

## 单测

### `ut` 目标不存在 / Catch2 找不到

```bash
bash thirdparty/fetch-vendor.sh --catch-only
rm -rf build-ut && mkdir -p build-ut && cd build-ut
cmake .. -DCMAKE_TOOLCHAIN_FILE=../cmake/toolchains/centos7-devtoolset-10.cmake \
  -DPLOUTUS_USE_SYSTEM_LIBS=ON -DPLOUTUS_BUILD_TESTS=ON
cmake --build . --target ut
ctest --output-on-failure -R ploutus_ut
```

默认选项 **431** 个用例（开 ZMQ/AMQP 与 CTP，不含 `[hide]` 性能项；另开 `-DPLOUTUS_BUILD_REM=ON` 再多 2 个，共 433）。局部调试（在 `build-ut/ploutus/` 下）：`./ut "[regression]"`（34）、`./ut "[bridge]"`（14）、`./ut "[trade_server]"`（56，`trade_server_test.cpp` 共 64 例）、`./ut "[split]"`（8）、`./ut "[order_manager]"`（8）、`./ut "[account_guard]"`（6）、`./ut "[td_session]"`（11）、`./ut "[ftdc]"`（34）、`./ut "[spsc]"`（5）、`./ut "[ctp][td]"`（21）、`./ut "[ctp_config]"`（4）、`./ut "[risk_config]"`（5）、`./ut "[actor]"`（7）、`./ut "[engine]"`（9）、`./ut "[shutdown]"`（7）、`./ut "[capital_check]"`（3）、`./ut "[position_check]"`（2）、`./ut "[alert]"`（4）、`./ut "[strategy_engine]"`（6）、`./ut "[self_trade]"`（8）、`./ut "[margin]"`（10）、`./ut "[order_handler]"`（10）、`./ut "[strat_position]"`（3）。

完整说明（`regression_fixture.h`、`config_fake::init_conf_zero_risk`、目录布局）：[tests/README.md](../tests/README.md)。

---

## 仍无法解决时

收集以下信息便于排查：

1. `bash scripts/build-centos7.sh` 或所用构建脚本的 **cmake 配置段**（是否 Skipping）  
2. `file build/ploutus/libc_mod.so` 与 `ldd build/ploutus/libc_mod.so`（可选）  
3. **`bash scripts/run-ploutus.sh`** 复现命令与完整 stderr  
4. 是否使用实盘账号 / 哪一家 `mkt.Md.*` / `mkt.Td.*` type  

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **文档总索引** | [docs/README.md](README.md) |
| **构建脚本** | [scripts/README.md](../scripts/README.md) |
| **SDK / nullptr** | [VENDOR_SDK.md](VENDOR_SDK.md)、[ADAPTERS.md](ADAPTERS.md) |
| **拒单 / risk.conf** | [CONFIG.md](CONFIG.md)、[TRADE_SERVER.md](TRADE_SERVER.md) |
| **回测 PnL=0** | [BACKTEST.md](BACKTEST.md) |
| **录播冒烟** | [CI_REPLAY.md](CI_REPLAY.md) |
| **学习路径** | [LEARNING.md](LEARNING.md) |
| **SDK 升级** | [ADAPTERS_UPGRADE.md](ADAPTERS_UPGRADE.md) |
