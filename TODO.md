# mintrade / ploutus 改进 backlog

结构化待办清单（中文），只列还没做完的项，做完就从这里删掉（做过什么看 git log）。构建相关脚本见 `scripts/`、根目录 `CMakeLists.txt`。

---

## 短期可做

> 本节仅列 **仍开放** 项。

- [ ] **其余模块按 §注释 统一**：目前只改了 time 模块；其他模块中英混写、`/** */` 与 `//` 混用、部分 `.cpp` 缺职责描述、`@param` 与形参对不上，按模块逐个改
- [ ] **目录划分第 3 步：拆 CMake 库**：`ploutus_core` 拆成核心 / 实盘（含 adapters）/ 回测三个库，`libploutus.a` 暂留为汇总目标；除 CTP 外的适配器默认 OFF（需本机验证构建命令和 Python 打包）
- [ ] **目录划分第 4 步：config 拆分**（暂缓）：带账号密码的 `ctp_config.json`、`ploutus.json`、`template.json` 挪到 `config/live/`（仍不进 git），同步改文档和默认路径
- [ ] **录播样本合约与示例 conf 对不上**：`demo_generate_replay_sample` / `generate_replay_sample.py` / `run-cpp-demos.sh` 默认 rb1705，`config/symbol_list.conf` 把 rb 映射到 rb2610，策略和因子订阅不到样本行情：`demo_model_dumper` 写不出数据（退出码 1），回测类 demo 不下单。生成样本时设 `PLOUTUS_REPLAY_CONTRACT=rb2610` 可绕过。改默认合约会动 CI 回放基线，待定
- [ ] **回放样例累计量会回退**：`demo_generate_replay_sample.cpp` 里 `cum_vol = (i+1)*vol_delta` 不单调（2,6,12,20,10…），`total_volume` 应为逐笔累加；改它会变 `rb20161111.new` 与 CI 回放基线，待定

---

## Trade 模块改进 backlog

> 本节记录 Ts 与策略订单链的改进项；专篇见 [`docs/TRADE_SERVER.md`](docs/TRADE_SERVER.md)。

### P1（行为 / 正确性）

- [ ] **涨跌停价从 CTP 行情取**：IOC 按对手价 ±2 跳报价，贴近涨跌停时价格出界，被交易所拒单；策略下一次计算又发，反复被拒会耗掉 `max_orders` 额度和交易所报单笔数。应从 CTP 行情（`UpperLimitPrice` / `LowerLimitPrice`）拿当日涨跌停，策略报价截到界内，Ts 规则链对界外价格本地拒单
- [ ] **Python 绑定 `unresolved_orders` / `force_complete_order`**：运维从 `mkt.Ts` 查看待核对订单、人工结单，目前只有 C++
- [ ] **OES 行情适配器的回调线程不归 `shutdown()` 管**：`_spi_i` 自己起的行情 / 订阅回包线程仍只在 `_spi_i` 析构时 join，`oes::md_exchange_t::shutdown()` 只停 FTDC 模板那一层
- [ ] **回测 bridge 同步驱动策略、Ts 却是异步的**（待查）：`bridge_marketdata_t` / `regression_fast_t` 同步把行情推给策略后立刻 `process_orders()`，中间没有等 Ts 把单发到仿真柜台，成交可能依赖线程时序
- [ ] **多账户同时下单的缺口**：C++ 侧已能一个进程开多个 CTP 账户（流文件按账户分目录、`run.accounts` 入口），还剩：① Python `mkt.Ts` 只能用全局 `risk.conf`（C++ 可用 `new_trade_server_with_config`），`total_margin` / `max_daily_loss` / 启动持仓是按账户的；② 没有跨账户视图：风控限额、亏损熔断各账户各算，不汇总；自成交检查只在一个 Ts 内（同一实控人的多个账户有合规问题）
- [ ] **REM 断线后不重新登录**（实盘只用 CTP，暂缓）：SDK 没说会自动重连。做法：`needs_reconnect()` 为真，`do_reconnect()` 先 `DisConnServer` 再 `ConnServer`；`OnConnection` 带错误码按断线处理；本地主动断开（`LOCAL_DISCONN_SERVER`）不算断线
- [ ] **XTP / REM 行情 API 断线后不重新登录**（实盘只用 CTP，暂缓）：这两种行情 API 不自动重连，行情模板没有重连线程，重订阅用不上，那一路要重启才恢复
- [ ] **FTDC 行情：重新登录失败后不再重试**：`OnFrontConnected` 里登录请求没发出去、或登录应答失败，都只记日志；连接还在就不会再来 `OnFrontConnected`，这一路一直连着却没有行情，md 也没有状态推送。CTP 行情前置基本不校验账号，概率低。做法：订阅线程每秒醒来时，连着但没登录就带退避重发登录
- [ ] **`PLOUTUS_LOGD` 的参数总会求值**：宏展开成函数调用，`nano_to_string` 之类的参数不开 debug 也会算。改成先判级别再求值（宏之后不能再当表达式用）
- [ ] **USTP FAK 部分成交的订单回报**（实盘只用 CTP，暂缓）：`PartTradedNotQueueing` 把剩余量直接设成 `VolumeTraded`，只在成交回报晚于订单回报时才对；成交回报先到时剩余量算错、订单不结束。应改成和「已撤且有成交」分支一样按已累计的量扣减
- [ ] **XTP 成交 / 撤单回报记不进 Ts 账本**（股票，不在使用范围，暂不修）：订单事件的 `volume` 填累计成交量（应为本次增量），没填 `filled_volume` / `cancel_volume`，撤单时 `remain_volume` 填的是撤单量；成交回报直接丢弃。账本的累计量检查不过，订单和冻结资金一直挂着

### P2（架构 / 完善）

- [ ] **`SUB_STR` / `ACK_STR` 字符串通道**：见下方「长期 / 按需」同名项
- [ ] **`broker_t.cpp` FIX 实验收尾**：见下方「长期 / 按需」同名项

---

## 长期 / 按需

- [ ] **Python 3 迁移**：`scripts/run-ploutus.sh` 仍依赖 Python 2.7 + Protobuf 2.6.1；规划见 [`docs/PYTHON_MIGRATION.md`](docs/PYTHON_MIGRATION.md)（ctypes / pybind11 / 双栈，按团队排期）

- [ ] **CTP / 其他柜台 SDK 升级**：按 [`docs/ADAPTERS_UPGRADE.md`](docs/ADAPTERS_UPGRADE.md) bump `*VER` 与 `VENDOR_LIBS`

- [ ] **Trade Server `SUB_STR` / `ACK_STR`**：`msg_t.h` 已注释预留 `0x3000`/`0x3001`；`trade_server_t` 无字符串通道收发 — 若业务需要，补全收发与 [`tests/trade/`](tests/trade/) 用例（见 [`docs/SENDER_RECEPTOR.md`](docs/SENDER_RECEPTOR.md)）

- [ ] **`broker_t.cpp` FIX 实验收尾**：唯一未编入 `ploutus_core` 的 `.cpp`（[`broker_t.cpp`](src/core/pricer/broker_t.cpp)）；决定编入构建、归档或删除，避免与 Ts Protobuf 主路径混淆（见 [`src/core/README.md`](src/core/README.md) §未编入 ploutus_core）

- [ ] **高 GLIBCXX 适配器（gxmd/gxl2p/ustpl2/dcel2/oescap）**：CentOS 7 默认 OFF 已落地；迁移 EL8+ 或独立镜像后再评估默认开启与 CI 矩阵

- [ ] **regression / bridge 深度用例（可选）**：多 conf fixture、录播样本集成测（`bridge_market_data_t` / `regression_fast_t` 需录播文件 fixture）— 按需扩展

---

## 备注

- **CentOS 7 高 GLIBCXX 适配器**：默认 OFF；需 gxmd/gxl2p 等时 `-DPLOUTUS_BUILD_*=ON`
- **CI 流水线**：`ci.yml` — **`check-cpp-format.py`** → build → RPM smoke/artifact/verify → C++ demo `backtest` → Python/Replay smoke → `ploutus_ut`；步骤索引见 [`scripts/README.md`](scripts/README.md) §与 CI 的对应关系
- **第三方依赖**：默认 **vendored** — `PLOUTUS_USE_THIRDPARTY=ON`、`PLOUTUS_USE_SYSTEM_LIBS=OFF`（`cmake/PloutusThirdparty.cmake`）；离线拉取 `bash thirdparty/fetch-vendor.sh`；EL7 系统 `librabbitmq-devel` 见 `cmake/rabbitmq-c-system-compat`
- **C++ demo**：`src/examples/cpp/` **38** 个可执行 `demo_*`（含条件编译 XTP/REM/USTP/OES/L2 Md dump）；离线 **24** 个（`run-cpp-demos.sh core`）
- **单测**：`ploutus_ut` 默认 **378** 例，加隐藏用例共 **381**（随 CTP/REM/ZMQ/AMQP 条件编入增减）；`[regression]` **34**（策略 25 + bridge 9）、`[bridge]` **14**；`tests/trade/trade_server_test.cpp` **61** 例（`[trade_server]` **49**、`[self_trade]` **8**、`[margin]` **9**）；`[engine]` **9**、`[shutdown]` **7**；`[order_handler]` **9**、`[strat_position]` **3**；[`tests/README.md`](tests/README.md)
- **C++ 排版**：见 [`docs/CPP_STYLE.md`](docs/CPP_STYLE.md)；本地 `python3 scripts/format-cpp.py` / `python3 scripts/check-cpp-format.py`
- **未编入 `ploutus_core` 的 `.cpp`**：仅 [`broker_t.cpp`](src/core/pricer/broker_t.cpp)（FIX 实验，默认不编入；见 [`src/core/README.md`](src/core/README.md) §未编入 ploutus_core）
- **示例覆盖率**：12 适配器最小 Md 接入示例已齐（Python + C++ 或 `demo_md_l2_dump`）；L2 通用模板 [`md_l2_template.py`](src/examples/python/adapters/md_l2_template.py) + [ADAPTERS.md](docs/ADAPTERS.md)
- **文档入口**：**[docs/README.md](docs/README.md)**（`docs/` 分类索引与阅读顺序）；新人最短路径见该页 §推荐阅读路径；分阶段任务 [LEARNING.md](docs/LEARNING.md)；单测 [tests/README.md](tests/README.md)；排错 [TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)
- 清单刻意保持简短；细节见 [docs/README.md](docs/README.md) 与各专篇

---

## 参考命令

```bash
# ── 构建 ─────────────────────────────────────────────────────────────
# 默认全量（vendored thirdparty）
bash scripts/build-centos7.sh

# 离线 / 首次克隆拉取 vendored 源码
bash thirdparty/fetch-vendor.sh --vendored-only

# CTP 聚焦快速迭代
bash scripts/build-minimal.sh

# 回放 / 回测（核心 + CTP + C++ demo，无 ZMQ/AMQP）
bash scripts/build-replay.sh

# ── C++ demo（需 build-replay.sh 或 -DPLOUTUS_BUILD_CPP_EXAMPLES=ON）──
bash scripts/run-cpp-demos.sh              # 默认 core：24 个离线 demo
bash scripts/run-cpp-demos.sh backtest     # 快烟：3 个因子 demo
bash scripts/run-cpp-demos.sh list         # 分组与 demo 名

# 单个 demo 示例
./build/ploutus/demo_list_signals_conf
PLOUTUS_TRADING_DAY=20161111 ./build/ploutus/demo_generate_replay_sample

# ── Python 示例（需先构建）────────────────────────────────────────────
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/replay.py
bash scripts/run-ploutus.sh python2 src/examples/python/tools/list_signals_conf.py

# ── 单测 build-ut（与 CI 一致；CentOS 7 需 devtoolset-10）────────────
source /opt/rh/devtoolset-10/enable   # 或 scl enable devtoolset-10 bash
export CC=/opt/rh/devtoolset-10/root/usr/bin/gcc
export CXX=/opt/rh/devtoolset-10/root/usr/bin/g++

bash thirdparty/fetch-vendor.sh --catch-only
rm -rf build-ut && mkdir -p build-ut && cd build-ut
cmake .. \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=../cmake/toolchains/centos7-devtoolset-10.cmake \
  -DPLOUTUS_USE_SYSTEM_LIBS=ON \
  -DPLOUTUS_USE_THIRDPARTY=OFF \
  -DPLOUTUS_BUILD_ZMQ=ON \
  -DPLOUTUS_BUILD_AMQP=ON \
  -DPLOUTUS_BUILD_GXMD=OFF \
  -DPLOUTUS_BUILD_GXL2P=OFF \
  -DPLOUTUS_BUILD_USTPL2=OFF \
  -DPLOUTUS_BUILD_DCEL2=OFF \
  -DPLOUTUS_BUILD_OESCAP=OFF \
  -DPLOUTUS_BUILD_TESTS=ON
cmake --build . --target ut -j"$(nproc)"
ctest --output-on-failure -R ploutus_ut

# 按 Catch2 标签局部跑（工作目录：build-ut/ploutus/）
cd ploutus
./ut --list-tags
./ut "[smoke]"                 # regression + bridge 冒烟子集
./ut "[regression]"              # 策略 19 + bridge 9（共 28）
./ut "[regression][stop]"        # stop()：MR 撤单 / BAR·TOP 不撤
./ut "[regression][same_tick]"   # SAME_TICK_TAKER 同 tick / 下一 tick 不触发
./ut "[regression][risk]"        # Ts 零 max_size 拒单
./ut "[bridge]"                  # bridge 模块（14：smoke 4 + feed 5 + v3 2 + aggregate 3）
./ut "[bridge][regression]"      # bridge::regression_host_t feed/spit 等
./ut "[bridge][regressionv3]"    # regressionv3_t + td_sim 委托
./ut "[bridge][aggregate]"       # bridge_t PnL/lastupdate 聚合
./ut "[trade_server]"            # trade_server_t（51：trade_server_test.cpp 47 + order_split_test.cpp 4）
./ut "[self_trade]"              # 8：按合约自成交规则
./ut "[margin]"                  # 10：在途 / 持仓保证金
./ut "[trade][position]"         # 2：策略账按回报增量维护，不查 Ts；与 Ts 账本对得上
./ut "[trade][reconciliation]"   # 2：平仓 / 反手记账
./ut "[split]"                   # 8：反手拆单（平仓段 + 开仓段、父子单回报与撤单）
./ut "[account_guard]"           # 6：报单 / 撤单笔数、亏损熔断、停止交易
./ut "[td_session]"              # 11：柜台断线拒单、重连核对挂单、流水按交易日命名 / 换文件、策略暂停下单
./ut "[order_handler]"           # 9：策略侧下单 / 拒单回滚 / 撤单 / 断线暂停 / 按 logical_id 认领回报
./ut "[strat_position]"          # 3：position_monitor_t 本地账
./ut "[logger][core]"            # logger 单测
./ut "[fix][market_data]"        # FIX market_data 头
./ut "[adapter]"                 # CTP/REM 映射 smoke（需 SDK 已编入）
./ut "[adapter][ctp]"
./ut "[adapter][rem]"
```
