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
./ut "[regression]"          # 28：策略 regression_t（19，含 golden、FAST、并发）+ bridge::regression_host_t（9）
./ut "[golden]"              # 各交易模式逐笔下单与 tests/strategy/golden/ 基线比对
./ut "[bridge]"              # 14：smoke 4 + feed 5 + v3 2 + aggregate 3
./ut "[trade_server]"        # 51：trade_server_t（mkt.Ts）
./ut "[reconcile]"           # 终态回报对不上账本：向柜台查单、人工结单
./ut "[journal]"             # 订单日志与重启接管
./ut "[account_guard]"       # 6：报单 / 撤单笔数、亏损熔断、停止交易
./ut "[td_session]"          # 11：柜台连接状态（Ts 6 + order_handler_t 2 + Python 桥接 2 + CTP 1）
./ut "[risk_config]"         # 5：risk.conf 解析、多个 Ts 各用各的配置、行情给的涨跌停优先
./ut "[price_limit]"         # 2：策略报价截到涨跌停内并发 PRC_LMT；Ts 优先用行情给的涨跌停
./ut "[actor]"               # 4：Ts 工作线程执行器与定时任务
./ut "[md_merger]"           # 多路行情主备
./ut "[smoke]"               # regression + bridge 冒烟子集
./ut "[regression][risk]"    # Ts 零 max_size 拒单链
./ut "[bridge][regression][feed]"   # bridge feed/spit 行为 5 例
./ut "[bridge][regressionv3]"       # regressionv3_t + td_sim 2 例
./ut "[bridge][aggregate]"          # bridge_t PnL/lastupdate 聚合 3 例
./ut "[exchange]"            # 29：md_replayer 3 + td_rander 12 + td_pats 2 + td_console 12
./ut "[adapter][ctp]"         # CTP tick 映射与回报（需 CTP SDK 已编入）
./ut "[adapter][rem]"         # REM EES tick 映射（需 -DPLOUTUS_BUILD_REM=ON 且 REM SDK 在树内）
./ut "[zmq][middleware]"     # 需 cmake 时 PLOUTUS_BUILD_ZMQ=ON
./ut "[amqp][middleware]"    # 需 cmake 时 PLOUTUS_BUILD_AMQP=ON
```

列出全部用例：`./ut --list-tests`；列出标签：`./ut --list-tags`。

---

## 目录结构与职责

源码按**模块分子目录**（非扁平堆在 `tests/` 根下）：

| 目录 | 源文件（`CMakeLists.txt`） | 职责 |
|------|---------------------------|------|
| *(根)* | `main.cpp`、`tsan_suppressions.cpp` | Catch2 入口；TSan 构建内置的误报抑制（见 [CATCH2.md](../docs/CATCH2.md) §3.4） |
| *(根)* | `config_fake.h`、`fakeit.hpp` | 内存注入 `conf_t`；FakeIt（GCC/Clang） |
| `time/` | `time_test.cpp`、`clock_range_test.cpp`、`trading_hours_test.cpp`、`utils_test.cpp` | 交易日历（解析、格式化分别与原 `get_time` + `mktime`、`put_time` 写法逐位对比）、`clock_range_t`、交易时段、时间工具 |
| `core/` | `closure_test.cpp`、`lf_test.cpp`、`spsc_dispatch_pool_test.cpp`、`logger_test.cpp`、`log_throttle_test.cpp`、`market_data_test.cpp` | 闭包、无锁队列 / 线程池、SPSC 行情分发池、`logger_t` 文件 sink 与按级别跳过参数求值、日志限频、行情一致快照 |
| `conf/` | `conf_test.cpp`、`json_test.cpp`、`ctp_config_test.cpp` | `conf_t` 配置加载；`ploutus::json`（simdjson 封装）的取值转换、重复键、注释 / 末尾逗号 / BOM、解析失败、写出与合并；`demo_ctp_live` 的 CTP 账号文件（单账户 / 多账户、账户冲突检查） |
| `trade/` | `td_test.cpp`、`trade_server_test.cpp`、`order_ledger_invariant_test.cpp`、`order_recovery_test.cpp`、`order_split_test.cpp`、`order_manager_test.cpp`、`risk_config_test.cpp`、`position_margin_book_test.cpp`、`account_guard_test.cpp`、`td_session_test.cpp`、`self_trader_test.cpp`、`td_console_test.cpp`、`td_fake.*`、`scripted_td.h` | TD 抽象、`trade_server_t`、账本随机不变量、订单日志与重启接管、反手拆单、Ts 订单生命周期表、风控配置注入、账本的持仓 / 保证金两块、账户级关卡、柜台连接状态、自成交、控制台；`scripted_td.h` 是回报由测试逐条推送的柜台替身（可带连接状态和查单） |
| `runtime/` | `actor_test.cpp`、`engine_test.cpp` | 单工作线程执行器（Ts、FAST 模式共用）、`engine_t` 按依赖顺序关停 |
| `monitor/` | `alert_center_test.cpp` | 告警中心：节流、最近告警、出口、JSONL |
| `md/` | `md_test.cpp`、`md_merger_test.cpp`、`md_fake.*` | 行情适配、多路主备与 fake |
| `signal/` | `ss_test.cpp`、`ss_lock_test.cpp`、`md_cacher_test.cpp`、`bv_test.cpp` | Signal Server（含锁与回调、配置校验、出错重试）、本地行情缓冲（档位变少时清旧档）、BV 因子 |
| `strategy/` | `order_handler_test.cpp`、`losswin_handler_test.cpp`、`position_monitor_test.cpp`、`regression_smoke_test.cpp`、`pricer_mode_golden_test.cpp` + `golden/`、`subscriber_ack_test.cpp`、`callback_forward_test.cpp`、`strategy_engine_test.cpp`、`regression_fixture.h`、`td_fake.*` | 策略执行层、策略事件线程、`regression_t` 冒烟、交易模式金标准、订阅者收 ACK 时不改 Ss 缓冲、Python 桥接转发 `TD_SESSION` |
| `backtest/` | `md_replayer_test.cpp`、`td_pats_test.cpp`、`td_rander_test.cpp`、`bridge_regression_smoke_test.cpp`、`bridge_regression_feed_test.cpp`、`bridge_regressionv3_smoke_test.cpp`、`bridge_t_aggregate_test.cpp` | 对应 `src/core/backtest/`：录播回放、PATS / 随机仿真 Td、`bridge::regression_host_t` / `regressionv3_t` / `bridge_t` 回测包装与聚合 |
| `utils/` | `*_parser_test.cpp`、`cstr_copy_test.cpp`、`parse_number_test.cpp`、`gbk_to_utf8_test.cpp` | `symbol` / `signal` / `strategy` JSON 解析（`risk.conf` 见 `[risk_config]`）、定长字符串拷贝、数字解析、柜台 GBK 文本转 UTF-8 |
| `middleware/` | `amqp/*`、`zmq/*`（条件编入） | 仅当对应 `amqp_svr` / `zmq_svr` 目标存在时链接 |
| `fix/` | `market_data_request_test.cpp` | FIX `market_data/*` 头 accessor 冒烟（`[fix][market_data]`） |
| `adapters/` | `td_query_mapping_test.cpp`、`ftdc_md_template_test.cpp`、`ftdc_td_template_test.cpp`；`ctp_md_mapping_test.cpp`、`ctp_order_report_test.cpp`、`ctp_td_exchange_test.cpp`、`rem_md_mapping_test.cpp`（条件编入） | 柜台查询结果映射；FTDC 行情模板（断线重新登录后重订阅、同一合约只发一次订阅、订阅应答、通用转换）；FTDC 交易模板（同步发送失败转拒单、断线推送、单号解析钩子、订单离开跟踪钩子、查询登记与缓冲、断线时在途查询按失败交付、登录请求失败、重连线程）；CTP/REM 录播 tick → `market_data_t` 映射、CTP 回报归属（会话、OrderRef）；假 CTP API 驱动真实 CTP 交易适配器（`ctp_stub_trader_api.h` 由 `scripts/gen-ctp-stub-trader-api.py` 生成） |

中间件用例：**configure 时** `PLOUTUS_BUILD_ZMQ=ON` / `PLOUTUS_BUILD_AMQP=ON` 才会编入 `ut`（CI 默认开启，见下节）。

---

## Catch2 标签一览

| 标签 | 典型文件 | 说明 |
|------|----------|------|
| `[regression]` `[smoke]` | `strategy/regression_smoke_test.cpp` | 策略层 `regression_t` |
| `[regression][risk]` | 同上 | `init_conf_zero_risk` + Ts 拒单 |
| `[bridge]` `[regression]` | `backtest/bridge_regression_smoke_test.cpp`、`backtest/bridge_regression_feed_test.cpp` | 回测 bridge 包装（smoke + feed） |
| `[bridge]` `[regressionv3]` | `backtest/bridge_regressionv3_smoke_test.cpp` | 外接 Ss + `td_sim` |
| `[bridge]` `[aggregate]` | `backtest/bridge_t_aggregate_test.cpp` | `bridge_t` 多策略 PnL/lastupdate 聚合 |
| `[trade_server]` | `trade/trade_server_test.cpp` | `trade_server_t`：id 映射、规则链、账本、按单路由、配置重载 |
| `[reconcile]` | `trade/trade_server_test.cpp` | 终态回报对不上账本：进待核对表、向柜台查单、人工结单 |
| `[self_trade]` `[margin]` | `trade/trade_server_test.cpp` | Ts 按合约自成交、在途/持仓保证金 |
| `[margin][ledger]` | `trade/order_ledger_invariant_test.cpp` | 账本随机操作序列与独立模型逐步对照 |
| `[trade][ledger]` | `trade/trade_server_test.cpp` | 重载 `risk.conf` 时生效限额日志、删掉的按品种配置回到默认值 |
| `[capital_check]` | `trade/trade_server_test.cpp` | 盘中定时查资金、账本与柜台的保证金 / 余量对账；连续两次超差报 `margin_mismatch` / `headroom_shortfall` 告警、恢复报 `_cleared`（**3** 例） |
| `[position_check]` | `trade/trade_server_test.cpp` | 盘中持仓对账：启动快照后按 `position_check_seconds` 定时查（第一次多等半个间隔），连续两次对不上报一次 `position_mismatch`、对上报 `_cleared`，不改账本；`account_state()` 视图的持仓、保证金、对账标志（**2** 例） |
| `[position_book]` `[margin_book]` | `trade/position_margin_book_test.cpp` | 账本的持仓 / 保证金两块：柜台持仓按合约汇总、只有一方有仓的合约也比、连续次数清零、策略持仓均价；保证金率与成交保证金、预算来自配置或资金快照、资金对账连续计数（**6** 例） |
| `[journal]` `[recovery]` | `trade/order_recovery_test.cpp` | 订单日志读写（含发单前预取柜台单号时 `place` 行带单号、不写 `bind`）、重启接管上一次运行的在途单（含发出后马上崩溃、只有 `place` 行的单）；接管旧单撤单走 `EXT_ABT`，拒撤后重撤、撤单完结经 `order_handler_t` 回到 `regression_t` |
| `[split]` | `trade/order_split_test.cpp` | 反手拆单：按 `close_order` 拆成平仓段 + 开仓段、显式 `CLOSE` 拆平昨 + 平今、`max_size` / 保证金只算开仓段；Ts 父子单的回报汇总、撤父单撤子单、子单全拒才整单拒，`order_handler_t` 按一笔单记账，`split_order_t` 单独合成回报（**8** 例，其中 4 例也带 `[trade_server]`） |
| `[order_manager]` | `trade/order_manager_test.cpp` | 不起 Ts 单测 `order_manager_t`：在管订单按单号有序、引用稳定、同号覆盖；撤单挂起到能撤再取出、撤单在途不重发、拒撤清在途；结果未知请求按种类结清；结单离开订单表和待核对表并返回父单号；待核对保留首次时间；查单按单号轮转；重新登录排查单不覆盖已有请求；拆单父单登记与移除（**8** 例） |
| `[risk_config]` | `trade/risk_config_test.cpp` | `risk.conf` 解析（品种 → 合约、缺省值）、`from_file`、同一进程两个 Ts 各用各的配置、无参 `reload_config` 重新取配置、行情给的涨跌停优先于配置且重载后仍在（**5** 例） |
| `[actor]` | `runtime/actor_test.cpp` | `actor_t`：单线程按序执行、`call`、命名定时任务按到期先后 / 覆盖 / 取消、`stop` 清队列丢定时任务、线程持有 owner 到退出；多线程投递各自保序、工作线程上投递排到后面、到期定时任务排在同一批任务前、多个线程同时 `wait_idle`、任务抛异常不停线程（**7** 例） |
| `[alert]` | `monitor/alert_center_test.cpp` | `alert_center_t`：同一来源同一告警码节流并记被省掉的条数、关掉节流、最近告警只留 256 条、出口抛异常不影响别的出口、`reset`；JSONL 出口转义与逐行追加、打不开文件抛异常（**4** 例） |
| `[strategy_engine]` | `strategy/strategy_engine_test.cpp` | 策略事件线程：回报和任务按到达顺序在一个线程上处理、start 前排队、回报入队时拷贝、多生产者各自保序、队列满时生产者等待不丢、事件线程自己投满时当场处理、stop / 析构后丢弃、配置校验（**6** 例） |
| `[engine]` | `runtime/engine_test.cpp` | `engine_t`：按 策略 → Md → Ss → Ts → Td 关停、同一角色按登记反序、只执行一次（含多线程同时调用）、某个组件抛异常不影响其余、析构兜底、关停后登记抛异常、关停后才放掉引用（**9** 例） |
| `[shutdown]` | `trade/trade_server_test.cpp`、`strategy/regression_smoke_test.cpp`、`backtest/md_replayer_test.cpp`、`signal/ss_test.cpp` | 各组件的 `shutdown()`：Ts 处理完已排队的单再 join、之后的新单丢弃（用例让柜台替身挡住第一笔单，等 Ts 空闲后才放行，保证关停时队列里确实排着单；原先靠时序，偶发失败）、不能在自己的工作线程上关；策略关停后不处理行情不下单、FAST 排着的单作废且不等 late_exec；回放在回调里 / 别的线程关停；Ss 关停后因子不再更新、新订阅不受理（**7** 例） |
| `[json]` | `conf/json_test.cpp` | `ploutus::json`：缺键 / null 给默认值、数值 / bool / 字符串转换与抛异常、键名排序、重复键取后者、BOM / 注释 / 末尾逗号、根值后多余内容报错、解析失败保留原文档、移动后元素仍有效、`writer_t` 转义与回读、`merged_json` 合并规则（**8** 例） |
| `[account_guard]` | `trade/account_guard_test.cpp` | 按合约报单 / 撤单笔数（拆单按段数）、亏损熔断只触发一次、停止交易撤全部挂单只放行平仓、资金回报触发熔断、计数经订单流水在重启后接着算（**6** 例，1 例也带 `[journal]`） |
| `[td_session]` | `trade/td_session_test.cpp`、`strategy/order_handler_test.cpp`、`adapters/ctp_td_exchange_test.cpp` | 柜台未登录时 Ts 拒新单并通知策略、重新登录后逐笔查挂单并再查资金、登记时柜台还在登录；订单流水等登录给的交易日再按它命名，等不到返回空，换交易日重新登录时换文件、报单笔数从新文件算起；`order_handler_t` 断线期间丢弃新单；`callback_trader_t` / `callback_pricer_t` 把状态转给 Python 回调；CTP 登录推的状态带 TradingDay（**11** 例，2 例也带 `[callback]`，3 例也带 `[journal]`） |
| `[selftrade]` | `trade/self_trader_test.cpp` | `self_trader_t` 本地/Ts 边界 |
| `[strat_position]` | `strategy/position_monitor_test.cpp` | 策略本地仓位账 / PnL；每笔成交按所属委托价算理论价与滑点 |
| `[order_handler]` | `strategy/order_handler_test.cpp` | 策略本地仓位账：PLC_ORD 预扣、ORD_STS 增量更新、不向 Ts 查询；第一条回报按 `logical_id` 认领未确认单（乱序、迟到回报）；报价按当日涨跌停截、涨跌停变化时发 `PRC_LMT` |
| `[price_limit]` | `trade/risk_config_test.cpp`、`strategy/order_handler_test.cpp` | 当日涨跌停：策略买价不高于涨停、卖价不低于跌停，变化时先发 `PRC_LMT` 再发单；Ts 用行情给的涨跌停拒界外价格，`reload_config` 不清掉，无效值回到配置（**2** 例，分别也带 `[risk_config]`、`[order_handler]`） |
| `[exchange]` `[md_replayer]` | `backtest/md_replayer_test.cpp` | 录播 `SUB_MKT` → `ACK_MKT` → `PUB_MKT` 步进；回调里关停当前这条推完就返回、别的线程关停等回放返回（**3** 例，2 例也带 `[shutdown]`） |
| `[exchange]` `[td_rander]` | `backtest/td_rander_test.cpp` | 放行率 / 拒单率边界、固定 seed 可复现、拒单累计量自洽；订阅行情后按盘口撮合：不穿价 GFD 挂着等行情走到、穿价按对手价成交、IOC 不穿价撤单、涨跌停价上的止盈单挂着直到撤单、市价单看对手侧有没有量、没有行情的合约仍按委托价成交、`watch_market` 订阅（**12** 例；Ts 记账另 1 例在 `trade_server_test.cpp`） |
| `[exchange]` `[td_pats]` | `backtest/td_pats_test.cpp` | PATS 仿真撮合（**2** 例） |
| `[exchange]` `[td_console]` | `trade/td_console_test.cpp` | 控制台：按合约路由、盘口定价单等行情、一键平仓 / 换仓按真实行情链路触发、发单时不持锁（**12** 例） |
| `[md_merger]` | `md/md_merger_test.cpp` | 多路行情去重、主备切换、跨交易日 |
| `[md_cacher]` | `signal/md_cacher_test.cpp` | 本地行情缓冲：档位变少时清旧档 |
| `[ss][lock]` | `signal/ss_lock_test.cpp` | Ss 锁与回调：策略在 PUB_MKT 里退订不和别的合约的批结束互锁（本地 / 非本地 × 单线程 / 多线程分发）、在 ACK 回调里再订阅、两个策略共用的因子一个退订另一个照常收 |
| `[ss][config]` `[ss][erred]` `[ss][dep]` | `signal/ss_lock_test.cpp` | 不支持的 `signals.conf` 配置回拒绝而不退出；Md 拒过的合约下次订阅换新重试；port 和 dep 同合约的 `rel` 能就绪 |
| `[ss][map_reducer]` `[ss][cacher]` | `signal/ss_lock_test.cpp` | `map_reducer_t` 按 batcher 退订、被拒合约不登记后来者、receptor 抛异常不卡分发不乱配对；`signal_t` 快照不拼不同次更新 |
| `[market_data]` | `core/market_data_test.cpp` | seqlock 一致快照 |
| `[golden]` | `strategy/pricer_mode_golden_test.cpp` | 各交易模式逐笔下单与 `golden/` 基线比对；行为有意改变时 `PLOUTUS_UPDATE_GOLDEN=1` 重新生成 |
| `[fast]` `[concurrency]` | `strategy/regression_smoke_test.cpp` | FAST 延时下单；行情 / 回报 / 控制调用串行化 |
| `[subscriber_ack]` | `strategy/subscriber_ack_test.cpp` | `model_dumper_t` / `signal_dumper_t` / `regression_t` 收 ACK 时不写 Ss 缓冲 |
| `[callback]` | `strategy/callback_forward_test.cpp` | Python 桥接 `callback_trader_t` / `callback_pricer_t` 把 `TD_SESSION` 序列化交给回调（**2** 例） |
| `[td]` `[md]` `[ss]` | `trade/`、`md/`、`signal/` | 柜台与行情、Ss |
| `[order_handler]` `[losswin]` | `strategy/` | 订单与止盈止损 |
| `[logger]` | `core/logger_test.cpp` | `logger_t` 文件 sink；`PLOUTUS_LOG*` 关掉的级别不求参数、宏仍可当表达式用（**2** 例） |
| `[log_throttle]` | `core/log_throttle_test.cpp` | 日志限频：每个键第一条照打、间隔内只计数、过了间隔带出压掉的条数，键之间互不影响；`instance_tag` 带实例名（**3** 例） |
| `[gbk_to_utf8]` | `utils/gbk_to_utf8_test.cpp` | CTP 错误信息 GBK 转 UTF-8：纯 ASCII 原样、定长数组没有 `\0` 不越界、非法字节原样返回后照常转换、多线程（**5** 例） |
| `[strategy_parser]` 等 | `utils/` | 配置解析 |
| `[zmq][middleware]` `[amqp][middleware]` | `middleware/` | 条件编译 |
| `[fix][market_data]` | `fix/market_data_request_test.cpp` | FIX 行情消息头 |
| `[spsc]` | `core/spsc_dispatch_pool_test.cpp` | SPSC 行情分发池：三种等法（马上睡 / 先忙等再睡 / 一直忙等）下同一 key 保序；每投一条都等它处理完，2 万次不漏叫醒；队列满时 `try_post` 失败、`post` 等空位不丢不乱；睡着或忙等时 `stop` 能返回、可重复调、之后投的丢掉；绑核（**5** 例） |
| `[ftdc][md]` | `adapters/ftdc_md_template_test.cpp` | FTDC 行情模板：断线前订阅的合约在重新登录后重订阅、不再回 ACK；重连后登录请求没发出去、被拒、超时没应答的按间隔重发，登录上后照常补订，重试 3 次还不成就放弃、下次重连从头再来，断线中不重发，启动时登录请求没发出去的也重发；没应答的订阅重发后只 ACK 一次，断线期间退订的不再订阅；同一合约几个 receptor 排着时只发一次订阅、都收到 ACK 和 tick；没人订的合约来了 tick 不会在退订时被一并退掉；补订失败的合约有人再订时真的发给柜台、下次登录再补订，补订没回音时新来的订阅跟着应答 ACK；ACK 里退订的不登记，拒绝里重订会再发给柜台；不带合约的错误应答不动「订阅中」；通用转换的毫秒补零、不带结尾的日期字段、数组字段五档；receptor 在 PUB_MKT / ACK / 拒绝里抛异常不影响别的 receptor 和后面的 tick、ACK 里抛的照常登记；一个 tick 只转换一次、按登记顺序推；慢 receptor 堵满分发队列时 tick 不丢不乱；分发线程一直忙等 / 先忙等再睡时 tick 照样按顺序送到、关停能返回；配置了不存在的核照常收行情；API 工厂为空或返回空指针时构造函数抛异常（**25** 例，不依赖柜台 SDK） |
| `[ftdc][td]` | `adapters/ftdc_td_template_test.cpp` | FTDC 交易模板：下单 / 撤单 API 同步返回非 0 转 `REJECT` / `CANCEL_REJECTED`，断线推 `DISCONNECTED`，登录请求发不出去推 `LOGIN_FAILED`，不会自己重连的柜台由重连线程重新登录、关停时停掉重连线程（`[reconnect]` 2 例），本地单号走适配器解析钩子，订单离开跟踪时回调 `do_forget_order`，查询按请求号登记、多包累加、出错 / 发送失败 / 断线时回空结果（**14** 例，不依赖柜台 SDK） |
| `[ctp][td]` | `adapters/ctp_td_exchange_test.cpp` | 假 `CThostFtdcTraderApi` 驱动真实 CTP 交易适配器：登录与 OrderRef、撤单标识、成交去重与均价、他会话回报、外部撤单（含本地号撞号）、查询（手续费 / 持仓 / 资金 / 挂单）、恢复、断线、关停；交易流文件目录按账户分开、目录建不了时抛异常（**20** 例，需 CTP 适配器编入） |
| `[ctp_config]` | `conf/ctp_config_test.cpp` | CTP 账号文件：旧的单账户写法、`run.accounts` 多账户、`PLOUTUS_CTP_TD_KEY` 只取一个账户；同一条目 / 同一账户 / 同一流文件目录 / 共用风控文件 / 同一策略、多账户缺策略或风控文件、格式不对时拒绝，报错不带账户号（**4** 例） |
| `[adapter][ctp][smoke]` `[adapter][rem][smoke]` | `adapters/*_md_mapping_test.cpp` | 适配器 tick 映射（需对应 SDK 已编入） |
| `[hide][perf]` | `time/`、`utils/` | 性能用例，默认可跳过 |

---

## regression / bridge 专节

两套 **`regression_t` 不是同一个类**：

- **`ploutus::pricer::strategy::regression_t`** — 实盘/因子链路策略核心（`regression_smoke_test.cpp`）
- **`ploutus::bridge::regression_host_t`** — 回测薄包装（`feed` / `get_pnl` / `spit`）

### 共享 fixture

| 文件 | 作用 |
|------|------|
| [`config_fake.h`](config_fake.h) | `fake::config_t::init_conf()`：注入 `risk` / `symbol` / `signal` / `strategy`（含 **`regression.smoke`**）；`init_conf_zero_risk()` 将 `max_size` / `max_net_size` 置 0，供 Ts 风控拒单测试 |
| [`strategy/regression_fixture.h`](strategy/regression_fixture.h) | `regression_ss_fake_t`（模拟 Ss 订阅 ACK、`set_signal` / `update_md`）；`session_exchange_ns`、`fill_native_md` / `fill_pb_md` |
| [`strategy/td_fake.*`](strategy/td_fake.h) | 策略测试用假 TD，队列 `dequeue(place_order_t)` |

策略冒烟辅助函数（`regression_smoke_test.cpp`）：`drive_take_tick` 先 `PUB_SIG` 再 `PUB_MKT`（**md 时间戳须晚于 signal**，以便 `update_cmpl_signal` 复制组合信号），触发 `NEXT_TICK_MR` 下单路径。

### `strategy/regression_smoke_test.cpp`（23 例）

| 用例 | 标签 | 验证要点 |
|------|------|----------|
| `regression_t smoke construct` | `[regression][smoke]` | `new_strategy("regression.smoke", …)`；合约 `rb1705`；初始 PnL≈0、未 stop |
| `regression_t rejects an unknown pricer_type` | `[regression][smoke]` | 未知 `pricer_type` 时 `new_strategy` 抛异常 |
| `regression_t symbol params from conf` | `[regression][smoke]` | `symbol_parser` ticksize/multiplier/contract 与 fake conf 一致 |
| `regression_t start and strong signal can place order` | `[regression][smoke]` | `start()` + 强信号 tick → `fake_td_t` 收到 `place_order`，`volume > 0` |
| `regression_t skips trade logic on stale market data` | `[regression][stale]` | 本地收到时间 − 交易所时间超过 `max_md_delay_ms` 的 tick 不下单 |
| `regression_t does not reopen after the force flat time` | `[regression][force_flat]` | 过了强平时刻、收盘前不再开仓 |
| `regression_t stop cancels pending GFD for NEXT_TICK_MR` | `[regression][stop]` | `stop()` 后 fake TD 收到撤单 |
| `regression_t stop skips cancel for BAR_INTERVAL` | `[regression][stop]` | `stop()` 后 **无** 撤单 |
| `regression_t stop skips cancel for NEXT_TICK_TOP` | `[regression][stop]` | 同 BAR，`NEXT_TICK_TOP` 不撤 pending GFD |
| `regression_t SAME_TICK_TAKER …`（3 例） | `[regression][same_tick]` | 同 tick 下单 / md 晚于 signal 不下 / FILLED 回报 |
| `regression_t PUB_MKT updates lastupdate and count` | `[regression][smoke]` | `PUB_MKT` 更新 `lastupdate` 与 tick 计数 |
| `regression_t trade_server zero max_size rejects order` | `[regression][risk]` | `init_conf_zero_risk()` + `trade_server_t` → 驱动 tick 后 **无** 下单入队 |
| `regression_t FAST …`（5 例） | `[regression][fast]` | late_exec 期间只发一批；期间停策略则不发；期间关停策略则排着的单作废（也带 `[shutdown]`）；按最后送达的 tick 定价；late_exec ≥ 1 秒 |
| `regression_t shutdown ignores market data and places no orders` | `[regression][shutdown]` | `shutdown()` 后同样的强信号 tick 不下单；重复调用无害 |
| `regression_t serializes market data, order reports and control calls` | `[regression][concurrency]` | 行情、回报、控制调用经策略锁串行 |
| `regression_t GFD does not stack orders behind unconfirmed ones` | `[regression][gfd]` | 已发出未确认的单计入在途，不再叠单 |
| `regression_t weak opposite signal only pulls the pending reversal` | `[regression][gfd]` | 弱反向信号只撤反向在途单，不反向加仓 |

```bash
cd build-ut/ploutus && ./ut "[regression]"
```

### `backtest/bridge_regression_smoke_test.cpp`（4 例）

| 用例 | 标签 | 验证要点 |
|------|------|----------|
| `bridge regression_t smoke construct` | `[bridge][regression][smoke]` | 构造、`pnl`、`is_stop`、`spit()` 初始为空 |
| `bridge regression_t feed tick and signal without crash` | `[bridge][regression][smoke]` | 序列化 `PUB_MKT` / `PUB_SIG` `feed`，不崩溃 |
| `bridge regression_t ord sts feed` | `[bridge][regression][smoke]` | `ORD_STS`（FILLED）`feed` |
| `bridge regression_t strong signal may emit place order` | `[bridge][regression]` | 强信号 + 双 tick `feed`；`spit()` 解析 `place_order_t`（`rb1705`、`volume>0`、`price≈bid`） |

```bash
cd build-ut/ploutus && ./ut "[bridge]"
```

### `backtest/bridge_regression_feed_test.cpp`（5 例）

| 用例 | 标签 | 验证要点 |
|------|------|----------|
| `bridge regression_t weak signal does not place order` | `[bridge][regression][feed]` | 弱信号 + tick `feed` 后 `spit()` 为空 |
| `bridge regression_t spit consumes recorded place order` | `[bridge][regression][feed]` | 强信号下单后 `spit()` 解析 `place_order_t` 并消费缓冲区 |
| `bridge regression_t chained PUB_SIG via signal.more` | `[bridge][regression][feed]` | `signal.more` 链式因子更新 |
| `bridge regression_t market-only feed before signal does not crash` | `[bridge][regression][feed]` | 仅 `PUB_MKT` 先于信号不崩溃 |
| `bridge regression_t ORD_STS filled after place updates without stop` | `[bridge][regression][feed]` | 下单后 `ORD_STS` FILLED 不触发 stop |

### `backtest/bridge_regressionv3_smoke_test.cpp`（2 例）

| 用例 | 标签 | 验证要点 |
|------|------|----------|
| `bridge regressionv3_t smoke construct` | `[bridge][regressionv3][smoke]` | 外接 `regression_ss_fake_t` + `td_market_t` 构造；初始 PnL≈0 |
| `bridge regressionv3_t stats delegate to td_sim` | `[bridge][regressionv3][smoke]` | 成交/拒单/滑点统计委托 `td_sim_i` |

### `backtest/bridge_t_aggregate_test.cpp`（3 例）

| 用例 | 标签 | 验证要点 |
|------|------|----------|
| `bridge_t empty strategies aggregate zero pnl and lastupdate` | `[bridge][aggregate]` | 无策略时 PnL/lastupdate 为 0 |
| `bridge_t get_total_pnl sums registered strategies` | `[bridge][aggregate]` | 多策略 PnL 求和 |
| `bridge_t get_lastupdate is max across strategies` | `[bridge][aggregate]` | lastupdate 取各策略最大值 |

**bridge 合计 14 例**（`[bridge]` 标签）。其中 9 例同时带 `[regression]`（smoke 4 + feed 5）。

```bash
cd build-ut/ploutus && ./ut "[bridge]"
./ut "[bridge][regression][feed]"
./ut "[bridge][regressionv3]"
./ut "[bridge][aggregate]"
```

## `trade_server_test.cpp`

针对 [`trade_server_t`](../src/core/trade/server/trade_server_t.cpp)（Python `mkt.Ts`），配合 `config_fake.h`、`trade/td_fake` 与文件内 `recording_td_t`。覆盖 id 映射、撤单拒识、批量子单、conf 持仓/资金、init_query 链、查询槽位、按单 receptor 路由、`EXT_ABT` 透传、策略账本地增量更新等：

| 区域 | 验证要点 |
|------|----------|
| 下单 / id 映射 | 策略 id 与 TD id 分离；BAT 顺序映射；批处理中嵌套单笔 PLC_ORD |
| 撤单 / 拒单 | 策略 id → TD remapping；未映射 local_id → `REJECT`+`done`；max_size 拒单不转发 TD；批量子单拒单不 orphan receptor |
| **`EXT_ABT`** | 按 `exchange_id` 原样转发 Td（不查 idmap）；已有映射时 `local_id` 仍为策略侧值；`receptor` 透传 |
| 查询 | `QUE_ORD` 转发；`init_query` POS→CUSCAP 链；失败 POS/CUSCAP 可重试；`reload_position` 重置槽位 |
| 持仓 / 资金 | conf 灌仓后 POS_STS 不 double；`total_margin>0` 时 CUSCAP 不覆盖 conf；`total_margin==0` 赋值 |
| 路由 / 边界 | 每笔 `PLC_ORD` 的 `send` receptor 即回报目标（无策略名表）；无 pending 时 NEW 不映射 |
| 规则链 / 账本 | 按合约自成交检查、涨跌停与 `max_size` 拒单、在途/持仓保证金、conf 仓位对账与完全平仓/反手记账 |
| 策略账 | `order_handler_t` 只按 `ORD_STS` 增量更新本地仓位，不向 Ts 查询 |
| 终态回报核对 | 累计量对不上的终态回报进待核对表并向柜台查单；`force_complete_order` 人工结单（`[reconcile]`） |
| 仿真 Td | `td_rander_t` 拒单被 Ts 记账并释放占用（`[td_rander]`） |
| 限额日志 | 加载 / 重载 `risk.conf` 打每个合约生效的 `max_size` / `max_net_size` / `close_order`；删掉的按品种配置回到默认值并 WARN（`[ledger]`） |
| 盘中资金对账 | `capital_check_seconds` 到点再查资金、改成 0 停止；保证金 / 余量连续两次超差才 WARN（`[capital_check]`） |

文件内共 **65** 例：`[trade_server]`×53（其中 `[shutdown]`×2）、`[self_trade]`×8、`[margin]`×9、`[ledger]`×1、`[capital_check]`×3、`[position_check]`×2、`[log]`×1（日志标签带账户名、拒单日志限频）（标签有交叉）。账本随机不变量见 [`order_ledger_invariant_test.cpp`](trade/order_ledger_invariant_test.cpp)，订单日志与重启接管见 [`order_recovery_test.cpp`](trade/order_recovery_test.cpp)，反手拆单见 [`order_split_test.cpp`](trade/order_split_test.cpp)（`[split]`×8），Ts 订单生命周期表见 [`order_manager_test.cpp`](trade/order_manager_test.cpp)（`[order_manager]`×8），账户级关卡见 [`account_guard_test.cpp`](trade/account_guard_test.cpp)，柜台连接状态见 [`td_session_test.cpp`](trade/td_session_test.cpp)。策略侧另见 [`order_handler_test.cpp`](strategy/order_handler_test.cpp)（`[order_handler]`×9）与 [`position_monitor_test.cpp`](strategy/position_monitor_test.cpp)（`[strat_position]`×3）。

```bash
cd build-ut/ploutus && ./ut "[trade_server]"
cd build-ut/ploutus && ./ut "[self_trade]"   # Ts 规则链按合约自成交
cd build-ut/ploutus && ./ut "[selftrade]"   # self_trader_t 本地占位
cd build-ut/ploutus && ./ut "[margin]"
cd build-ut/ploutus && ./ut "[order_handler]"
cd build-ut/ploutus && ./ut "[strat_position]"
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

1. **目录**：与被测模块一致（改 `trade_server_t` → `trade/`；改 `regression_t` → `strategy/` 或 `backtest/`；改录播、仿真 Td、bridge → `backtest/`）。
2. **注册**：在 [`CMakeLists.txt`](CMakeLists.txt) 的 `_ut_srcs` 中追加 `.cpp`。
3. **配置**：优先 [`config_fake.h`](config_fake.h) 的 `init_conf()` / `init_conf_zero_risk()`，或 `_load_conf` 追加 JSON；避免依赖仓库外绝对路径。
4. **假柜台**：
   - 通用 TD：`trade/td_fake.*`
   - 策略专用：`strategy/td_fake.*`
   - 仅需记录发单/撤单/查询：参考 `trade_server_test.cpp` 内联 `recording_td_t`
5. **标签**：`TEST_CASE("…", "[模块][子场景]")`，便于 `./ut "[tag]"` 与 CI 局部调试。
6. **regression 类测试**：复用 [`regression_fixture.h`](strategy/regression_fixture.h) + `regression.smoke` 策略块；bridge 侧用 `fill_pb_md` / `SerializeAsString` + `feed`。
7. **代码格式**：遵循 [§ 单测 C++ 格式规范](#单测-c-格式规范)（范本 [`backtest/bridge_regression_smoke_test.cpp`](backtest/bridge_regression_smoke_test.cpp)）；全库规范见 [`docs/CPP_STYLE.md`](../docs/CPP_STYLE.md)。

性能或超长用例请加 `[hide]`，避免拖慢默认 `ploutus_ut`。

---

## 单测 C++ 格式规范

**范本**：[`backtest/bridge_regression_smoke_test.cpp`](backtest/bridge_regression_smoke_test.cpp)

| 项 | 约定 |
|----|------|
| 文件头 | 版权块 + 一行类/文件职责描述；`*/` 后不要空行，紧接 `#ifndef` |
| `#include` | `"本地"` → 空行 → `<ploutus/protobuf/...>` → 空行 → `<catch.hpp>` + 标准库 |
| `using` | 每个单独一行，紧跟 include 块 |
| 匿名 / 具名 `namespace` | `{` 后不要空行；内部 4 空格；`} // namespace` 或 `} // namespace foo` |
| 类继承 | `class foo_t : public bar_t`（冒号前有空格） |
| 访问说明符 | `public:` / `private:` 比 `{` 多 4 空格；成员再多 4 空格 |
| 函数 / 方法定义 | 每个定义结束的 `}` 后空一行（`else`/`catch` 等续接除外）；范本 [`md/md_test.cpp`](md/md_test.cpp) |
| 相邻 `if` | 同级连续 `if` 之间空一行（`else if` 链除外）；范本 [`middleware/zmq/md_routing_test.cpp`](middleware/zmq/md_routing_test.cpp) |
| helper / 局部 fake | 放匿名 namespace，不散落在 `TEST_CASE` 前 |
| `TEST_CASE` | `init_conf()` 后不要空行；标签 `"[模块][场景]"` |
| 多参数换行 | 续行与第一个参数对齐 |

已对齐的参考文件：`strategy/regression_smoke_test.cpp`、`strategy/regression_fixture.h`。

---

## 用例规模（参考）

| 范围 | 约略 `TEST_CASE` 数 |
|------|---------------------|
| 默认 `ploutus_ut`（默认选项：开 ZMQ/AMQP 与 CTP，不含 `[hide]`） | **431**（另开 REM 再多 2 个） |
| 含 `[hide][perf]` 等性能用例 | **434** |
| 其中中间件（`[middleware]`，未开 ZMQ/AMQP 时不编入） | **19** |
| `./ut "[exchange]"` | **29** |
| `./ut "[regression]"`（策略 + bridge，均带该标签） | **34** |
| `./ut "[bridge]"` | **14** |
| `./ut "[trade_server]"` | **57**（`trade_server_test.cpp` 53 例 + `order_split_test.cpp` 4 例；`trade_server_test.cpp` 共 65 例） |
| `./ut "[split]"` | **8** |
| `./ut "[order_manager]"` | **8** |
| `./ut "[risk_config]"` | **4** |
| `./ut "[actor]"` | **7** |
| `./ut "[alert]"` | **4** |
| `./ut "[strategy_engine]"` | **6** |
| `./ut "[position_book]"` / `"[margin_book]"` | **4** / **2** |
| `./ut "[position_check]"` | **2** |
| `./ut "[engine]"` | **9** |
| `./ut "[shutdown]"` | **7** |
| `./ut "[json]"` | **8** |
| `./ut "[account_guard]"` | **6** |
| `./ut "[log_throttle]"` / `"[gbk_to_utf8]"` | **3** / **5** |
| `./ut "[td_session]"` | **11** |
| `./ut "[capital_check]"` | **3** |
| `./ut "[self_trade]"` | **8** |
| `./ut "[margin]"` | **10** |
| `./ut "[order_handler]"` | **11** |
| `./ut "[strat_position]"` | **3** |
| `./ut "[md_merger]"` | **17** |
| 其中策略 `[regression]` 仅 | **25** |
| 其中 bridge `[regression]` 仅 | **9** |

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
