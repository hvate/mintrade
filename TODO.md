# mintrade / ploutus 改进 backlog

结构化待办清单（中文）。已完成项用 `- [x]`，开放项用 `- [ ]`。构建相关脚本见 `scripts/`、根目录 `CMakeLists.txt`。

---

## 已完成

- [x] **CMake 统一构建**：根 `CMakeLists.txt` + `cmake/`；`scripts/build-centos7.sh`（devtoolset-10、系统 `-devel` 包默认）
- [x] **移除 legacy GNU Make**：各目录独立 Makefile / MSVC 工程已清理，仅保留 CMake 入口
- [x] **CentOS 7 引导**：`scripts/bootstrap-centos7.sh`（yum、pip cmake、devtoolset-10 等）
- [x] **最小 / 回放构建脚本**：`scripts/build-minimal.sh`（CTP + 核心 + ZMQ/AMQP）、`scripts/build-replay.sh`（核心 + CTP，无中间件）；README「构建方式」已同步
- [x] **可选 ccache**：`build-centos7.sh` 检测到 `ccache` 时自动启用编译缓存
- [x] **厂商库 RPATH**：`libc_mod.so` 使用 `$ORIGIN`，厂商 `.so` 复制到 `build/ploutus/`（见 `cmake/PloutusCommon.cmake`、`docs/VENDOR_SDK.md`）
- [x] **libpcap 运行时说明与检查**：`scripts/check-libpcap.sh`（gxl2p/oescap 等 soname 兼容）
- [x] **Python 运行环境**：`scripts/run-ploutus.sh`（`LD_LIBRARY_PATH`、`PLOUTUS_HOME`）；示例 `src/examples/python/ploutus_env.py`
- [x] **公共头与 libs 布局**：`include/ploutus/` symlink、`libs/` 静态库输出约定
- [x] **CI**：`.github/workflows/ci.yml` — 全量 `build-centos7.sh`、Python/RPM/Replay/C++ demo 烟测、`ploutus_ut`（细节见「近期完成」）
- [x] **Catch2 单测头获取**：`thirdparty/fetch-vendor.sh --catch-only`（默认 pin 1.12.2）
- [x] **清理重复 Catch 目录**：仅保留 `thirdparty/catch-1.12.2/`；已删除 `catch-1.12.1/` 并统一 CMake/脚本引用
- [x] **文档**：`README.md`、`docs/LEARNING.md`、`docs/VENDOR_SDK.md`、`CONTRIBUTING.md`、`NAMING.md`、`ADAPTERS_UPGRADE.md` 等
- [x] **TradeServer / 策略路径日志**：`trade_server_t`、`regression_t`、`order_handler_t` 关键订单/映射路径结构化日志（级别、local_id、contract）

### 近期完成

- [x] **P0 全量构建验证**：删除误生成的 `build/build/`；`build-centos7.sh` 显式 `-DPLOUTUS_BUILD_ZMQ/AMQP=ON`、相对 `BUILD_DIR` 锚定与嵌套目录检测；构建后 middleware 自检
- [x] **`get_position_config.py`**：`QueryDumper` 改为 `query_comission` / `query_position()`（与 `query_contract.py`、`query_position.py` 一致）
- [x] **CI 与本地构建矩阵对齐**：`ci.yml` 单测 cmake 与 `build-centos7.sh` 默认选项（ZMQ/AMQP ON、高 GLIBCXX 适配器 OFF）一致
- [x] **`listener.py` protobuf 路径**：生成/引用路径与仓库布局对齐
- [x] **`ver.py` `VERSION` 引号**：版本字符串常量格式修正
- [x] **`amqsvr.py` / `amqmd.py`**：`TickDumper` 级别、`Strategy` API、snake_case 重命名
- [x] **`zmqsvr.py` / `zmqmd.py`**：同上类 API/命名修复
- [x] **`query_contract.py` / `get_contract_query_config.py`**：`QueryDumper` API 对齐
- [x] **`trade_server.py`**：`Strategy` API + `signals.conf` fixture
- [x] **`rem_trade_demo.cpp`**：位于 `src/adapters/rem/demo/`
- [x] **`src/examples/README.md`**：示例按场景分类索引
- [x] **模块命名文档**：`src/core/README.md`、`docs/MODULES.md`
- [x] **`docs/AMQP.md`**：AMQP 中间件说明
- [x] **CentOS 7 默认关闭高 GLIBCXX 适配器**：`build-centos7.sh` 默认 `OFF` — `gxmd`、`gxl2p`、`ustpl2`、`dcel2`、`oescap`（需时 `-DPLOUTUS_BUILD_*=ON`）
- [x] **`libc_mod` Boost.Filesystem 链接**：CMake 补全 filesystem 依赖
- [x] **文档全面审计（2026-06）**：根 README、`docs/*`、examples/tests/core/include/packaging/libs README 与 CI 注释对齐当前 CMake/脚本布局；修正 ZMQ 默认选项、bridge 示例覆盖度、中间件 `#include <zmq/...>` / `<amqp/...>` 说明
- [x] **`src/core/pricer/strategy/README.md`**：Strategy 执行层（`regression_t`、`pricer_type`、Python 绑定、与 bridge 区别）；§10 示例指向 pricer/strategy demo
- [x] **`src/core/fix/` 恢复**：`new_order_single_t`、`execution_report_t`、`message_i`、FIX types/components；`broker_t.cpp` 引用已对齐
- [x] **文档二次审计（2026-06）**：全项目 README 同步 `fix/`、strategy README 交叉引用、未编入 `ploutus_core` 的 `.cpp` 说明
- [x] **`docs/BACKTEST.md`**：带因子回测路径 A/B、C++ demo 对照、§7 四类 conf 字段表与对齐清单
- [x] **`docs/ZMQ.md`**：ZMQ 双通道、`md_exchange_t` 构造/订阅/收包流程；`MODULES.md` / `cpp/README.md` 交叉链接
- [x] **Python 示例归位**：脚本在 `src/examples/python/`，示例 conf 在 `config/`
- [x] **`regression_smoke` / `bridge_regression` 冒烟**：`tests/strategy/regression_smoke_test.cpp`、`backtest/bridge_regression_smoke_test.cpp` 编入 `ploutus_ut`（CI `ctest -R ploutus_ut`）
- [x] **`regression` / `bridge` 单测基线**：`regression_fixture.h`、`config_fake::init_conf_zero_risk`；策略（构造 / symbol / 强信号下单 / stop / same_tick / Ts 拒单）与 bridge（构造 / feed tick·信号 / ORD_STS / 强信号 + `spit()`）用例；计数见 [tests/README.md](tests/README.md)
- [x] **中间件单测（条件编译）**：`tests/middleware/zmq/`、`amqp/`（`msg_t`、路由/分发）；ZMQ/AMQP 开启时链入 `ut`
- [x] **`ploutus_env.py` 运行时修复**：protobuf 交叉 import、UTF-8 头、从 `examples/` 运行自动补 CTP 等厂商 `LD_LIBRARY_PATH`
- [x] **`src/core/signal/README.md`**：Signal Server 因子架构与 `signals.conf`
- [x] **`src/core/signal/algorithm/README.md`**：12 种因子 `var` 算法专篇；与 signal/README、CONFIG、LEARNING 等交叉链接
- [x] **移除 `compat/ploutus`**：整目录删除；endian/duration/fmt 等内联或迁至 `utils/`、`time/`、spdlog/fmt、Boost
- [x] **`tests/` 重组**：按 `time/`、`core/`、`trade/`、`md/`、`signal/`、`strategy/`、`bridge/`、`utils/`、`middleware/` 分子目录；[tests/README.md](tests/README.md)
- [x] **根 `README.md` 新人阅读顺序**：MODULES → core/README → [pricer/README](src/core/pricer/README.md) → signal/README → pricer/strategy/README → LEARNING → examples/README → BACKTEST
- [x] **`trade_server_t` 单元测试**：`tests/trade/trade_server_test.cpp`（下单 id 映射、撤单映射、风控拒单、QUE_ORD 转发、POS/CUSCAP 去重、`EXT_ABT` 透传等；计数见 [`tests/README.md`](tests/README.md)）
- [x] **`VENDOR_SDK.md` QUERY 说明**：各柜台 `query_t` / 持仓资金查询差异、工厂 `nullptr` 行为与示例配置（§「查询（query_t）与持仓 / 资金」）
- [x] **REM 深度 `remd` 适配器**：`src/adapters/remd/md_exchange_t.cpp` 的 `SystemHandle` 等系统消息分支已实现
- [x] **CONFIG.md / PROTOBUF.md**：四类 JSON 配置专篇 + `msg_t`/Protobuf 协议；README / LEARNING / BACKTEST / MODULES 交叉链接；文档表补 `ZMQ.md`
- [x] **scripts/README.md / TROUBLESHOOTING.md**：构建运行脚本索引 + 常见错误排错；根 README「常见问题」指向专篇
- [x] **TRADE_SERVER.md**：`trade_server_t` / `mkt.Ts` 专篇（id 映射、准入规则链、账本、回报路由、`init_query` 回报链、§线程与并发）
- [x] **CI 回放 smoke**：[`CI_REPLAY.md`](docs/CI_REPLAY.md) + `ci.yml` Replay smoke 步骤（generate → verify → MdReplayer）
- [x] **ADAPTERS.md + md_l2_template.py**：L2/深度柜台能力矩阵、Python type 表、最小 TickDumper 模板
- [x] **tests/README.md 单测说明**：`ploutus_ut` 运行方式、Catch2 标签速查与用例计数；与 CI 对齐
- [x] **LEARNING.md C++ demo 优先重组**：Phase 0–8（demo 主线 → 源码 → bridge/Python → 单测）；交叉链接见各专篇
- [x] **ZMQ.md 详版**：架构与双通道、地址与消息流、Python/C++ API、双终端 runbook、ZMQ vs AMQP、排错
- [x] **已移除 adapter 文档与实现对齐**：[`ADAPTERS.md`](docs/ADAPTERS.md) §「已移除适配器」与 `src/python/mkt.cpp` `fail_md`/`fail_td`；README / VENDOR_SDK 修正 assert 误述
- [x] **文档重叠整理 + demo 计数同步**：权威 banner（scripts / tests / BACKTEST / ADAPTERS / CONFIG 等）；[`bridge/README.md`](src/core/backtest/bridge/README.md)、[`pricer/README.md`](src/core/pricer/README.md)、[`LEARNING.md`](docs/LEARNING.md) Phase 0–8；根 README 精简为索引；README / BACKTEST / scripts / cpp/README demo 计数对齐
- [x] **C++ demo 体系（`cpp_demos`）**：`src/examples/cpp/` — Signal、Query、bridge、录播/校验、cond_trader/model_dumper、pricer/strategy、中间件（CTP/ZMQ/AMQP 条件编译）、柜台 Md dump（XTP/REM/USTP/OES/L2），共 **38** 个 demo；`demo_ctp_live` 以 `--connect`/`--strategy`/`--full` 分层；`PLOUTUS_BUILD_CPP_EXAMPLES` + `scripts/run-cpp-demos.sh`；索引见 [cpp/README.md](src/examples/cpp/README.md)
- [x] **Signal 模块示例与文档**：Python `list_signals_conf.py`、`print_market_update_factors.py`；[`signal/README.md`](src/core/signal/README.md) §16 七步链路（含 C++ 对等 demo）已跑通
- [x] **`container_monitor` / `lf_thread_pool` 注释澄清**：FIFO 队列语义、有界阻塞行为（`container_monitor.h`、`lf_thread_pool.h`）
- [x] **`lf_thread_pool::kill()` 防御性检查**：`kill()` 校验 `killed_` 回传 id、`find_if` 未命中 `assert`；`kill_all()` 无进展时 `assert` 后 break（`lf_thread_pool.h`）
- [x] **文档路径与目录对齐（2026-06）**：全项目 24+ md 统一 `tests/`、`thirdparty/`（非 `src/thirdparty`）；README P0/P1 索引、根 README「已移除适配器」与 ADAPTERS 交叉引用
- [x] **CI `fetch-vendor` 路径修正**：`.github/workflows/ci.yml` 使用 `bash thirdparty/fetch-vendor.sh --catch-only`（修正误写的 `src/thirdparty/`）
- [x] **根 README「数据流（实盘）」**：补充 sender/receptor 模型、与回测/MdReplayer 差异、典型 Python/C++ 骨架；链至 [`SENDER_RECEPTOR.md`](docs/SENDER_RECEPTOR.md)
- [x] **`docs/SENDER_RECEPTOR.md`**：`sender_i`/`receptor_i`/`msg_t` 通信模型专篇；local/remote 订阅语义（`is_local`）与 tick→策略全链路
- [x] **默认 vendored thirdparty 构建**：`PLOUTUS_USE_THIRDPARTY=ON`（`cmake/PloutusThirdparty.cmake` 默认）；`scripts/build-centos7.sh`、根 README 第三方依赖表与 `thirdparty/fetch-vendor.sh` 路径对齐
- [x] **AMQP `rabbitmq-c` 头兼容 shim**：`cmake/rabbitmq-c-system-compat`（EL7 系统包扁平 `amqp.h`）；[`AMQP.md`](docs/AMQP.md)、[`CONTRIBUTING.md`](docs/CONTRIBUTING.md) 说明
- [x] **scripts/ 脚本对齐（2026-06）**：`bootstrap-centos7.sh`、`fetch-vendor`/`thirdparty/` 路径、`run-cpp-demos.sh` 修复；[`scripts/README.md`](scripts/README.md) 为构建运行权威索引
- [x] **C++ demo 运行时与 ZMQ 文档**：`demo_common.hpp` 路径解析（仓库根 / `build/ploutus/`）；`demo_zmqmd` 未设 `PLOUTUS_TRADING_DAY` 时默认本地当天；[`cpp/README.md`](src/examples/cpp/README.md) ZMQ runbook 扩充
- [x] **`logger_test.cpp` 单测**：[`tests/core/logger_test.cpp`](tests/core/logger_test.cpp)（`[logger][core]`）
- [x] **`fix/market_data/` 头补全**：`market_data_request_t`、`market_data_snapshot_full_refresh_t` 及组件头；[`tests/fix/market_data_request_test.cpp`](tests/fix/market_data_request_test.cpp)（`[fix][market_data]`）
- [x] **适配器录播级 smoke 单测**：CTP / REM 深度 tick → `market_data_t` 映射（[`tests/adapters/*_md_mapping_test.cpp`](tests/adapters/)，标签 `[adapter][ctp|rem][smoke]`；[`src/adapters/*/md_mapping_t.h`](src/adapters/ctp/md_mapping_t.h)）；SDK 未编入时 CMake 跳过
- [x] **`run-cpp-demos.sh` 分组跑 demo**：默认 `core` 串行 **24** 个离线 demo；`backtest`（3 快烟）、`replay`/`signal`/`query`/`bridge`/`pricer`、`middleware`（ZMQ/AMQP 有界 timeout）、`ctp`（dry-run）；`list` 列出分组；支持 `PLOUTUS_TRADING_DAY` / `PLOUTUS_CONTRACT`
- [x] **`regression_t::stop()` 条件逻辑修复**：`NEXT_TICK_TOP` / `BAR_INTERVAL` 停止时不撤单 / 平仓；[`regression_smoke_test.cpp`](tests/strategy/regression_smoke_test.cpp) `[regression][stop]` **3** 例（MR 撤 pending GFD / BAR·TOP 不撤）；`config_fake` 有 `regression.stop.mr` / `regression.stop.bar` / `regression.stop.top`
- [x] **`SAME_TICK_TAKER` 策略链路补全**：`same_tick_mode_t` 的 PUB_MKT → `same_tick_md_logic()`、PUB_SIG → `same_tick_signal_logic()`，ORD_STS 走默认 `on_result`；`signal_logic.h` 的 `update_cmpl_signal_same_tick`；[`regression_smoke_test.cpp`](tests/strategy/regression_smoke_test.cpp) `[regression][same_tick]` 3 例
- [x] **删除 `signal_tester_t.cpp`**：FIX 版 `tick_dumper_t` 实验已移除；未编入 `ploutus_core` 的 `.cpp` 仅剩 `broker_t.cpp`（FIX WIP，保持原状不编入默认构建）
- [x] **FTDC MD `raw_data_process` 重复调用**：`md_exchange_imp_t.h` `OnRtnDepthMarketData` 中预处理移出 `find_receptors` 循环，每 tick 只执行一次
- [x] **FTDC MD 构造/登录加固**：`login_done_` + `wait_for(30s)`；超时/失败先放锁再 `Release(phost_)` 并 `throw`；`OnRspUserLogin` 安全判 `pRspInfo`；登录成功后再起 `subscribe_thread_`（`subscribe_thread_running_`）；析构 `notify_all` + `join` + `phost_` 判空 Release
- [x] **FTDC MD `OnRspSubMarketData` 空指针**：`pSpecificInstrument==nullptr` 且有 ErrorID 时遍历 `subscribing_` fail all pending；无错误仅 WARN return
- [x] **FTDC TD 登录状态机**：`login_done_` + `wait_for(30s)` + 失败 Release/throw；`needs_authenticate` / `do_authenticate` / `on_front_connected` 钩子；CTP 认证失败 `complete_login_attempt(false)`；`OnRspUserLogin` 判空
- [x] **FTDC TD 去成员遮蔽**：基类 `login_`/`phost_`/`request_id_`/`mutex_` 提至 `protected`；CTP `exchange_imp_t` 删除重复成员；`InterfaceProductInfo` 迁入 `set_loginreq_field`
- [x] **FTDC TD 下单/回报 P0**：`parse_order_ref_id` 十进制统一 OrderRef；SPI 判空；`handle()` 加锁查找 + `weak_ptr` 失效防护
- [x] **FTDC TD 查询发送失败回调**：`do_query_action_with_id` 返回非 0 → `fail_query_send` 推空结果并清理 `que2receptor_`；COMMISS 失败也 `recv`
- [x] **FTDC TD `request_id_` → `atomic<int>`**：与 CTP `nRequestID` 一致；`next_request_id()` 统一发号
- [x] **FTDC TD facade `make_unique`**：CTP/REM/USTP/XTP `td_exchange_t` 实现类
- [x] **单测 CTP OrderRef 解析**：[`tests/adapters/ctp_order_report_test.cpp`](tests/adapters/ctp_order_report_test.cpp)（`[adapter][ctp][orderref]`）
- [x] **core / middleware 中文注释（2026-06）**：pricer/strategy、signal、trade、exchange/ftdc、bridge、interface、middleware 等模块/函数/成员说明（参照 `datum_t.h`、`order_handler_t.h`）
- [x] **`#include <ploutus/...>` 路径统一**：`src/core`、adapters、middleware 公共头对齐 `include/ploutus/` 前缀
- [x] **`include/ploutus/` symlink 补全**：bridge、conf、exchange、interface、log、pricer、protobuf、signal、time、trade、utils（维护脚本 `scripts/create-include-symlinks.sh`）
- [x] **删除 `demo_backtest.cpp`**：GBK 乱码，且与 `demo_market_update_backtest` 重复
- [x] **多余头文件 / `using` 清理**：`signal_logic.h`、`utils.h`、`bridge_marketdata_t.h` 等；`scripts/apply-unused-includes.py` 显式跳过 thirdparty
- [x] **ZMQ / AMQP middleware 头注释**：`md_server_t`、`channel_t` 等 fanout/双端点角色与链路中文说明
- [x] **FTDC MD `OnRtnDepthMarketData` 判空**：`md_exchange_imp_t.h` 对 `pDepthMarketData==nullptr` 打 `PLOUTUS_LOGW` 并 return
- [x] **FTDC MD `RegisterFront` 生命周期**：增成员 `ip_` 保存前置地址，`RegisterFront(const_cast<char*>(ip_.c_str()))`（对齐 TD `ip_` 模式，避免构造参数悬空）
- [x] **`demo_ctp_live` connect 查询串行**：`demo_ctp_common.hpp` 先 `POSITION`，收到 `POS_STS` 后再发 `CUSTOMERCAPITAL`，缓解 CTP 查询流控 error -2（`PLOUTUS_CONNECT_QUERY_DELAY` 仅推迟首次查询，不能替代两笔间隔）
- [x] **`demo_xtp_md_dump`**：`xtp::md_exchange_t` → `tick_dumper_t` → FileSysDb，对等 `xtp.py`；`PLOUTUS_XTP_MD_*` 环境变量，无硬编码凭证
- [x] **`demo_rem_md_dump` / `demo_ustp_md_dump`**：对等 `rem.py` / `ustp.py`；`PLOUTUS_REM_MD_*` / `PLOUTUS_USTP_MD_*`；条件编译 `PLOUTUS_BUILD_REM` / `USTP`
- [x] **`demo_md_l2_dump`**：统一 L2/深度落盘，对等 `md_l2_template.py`；`PLOUTUS_MD_L2_VENDOR` 选择 remd/oes/sipui/oescap/ustpl2/gxl2p/dcel2/gxmd（按 CMake 编入的适配器）
- [x] **CTP TD `PosiDirection` 持仓方向**：`OnRspQryInvestorPosition` Short→`flag=-1`、Long/Net→`flag=1`、未知 `PLOUTUS_LOGW`（移除 Net `'1'` 的 `assert(false)`）；零持仓跳过；`bIsLast` 聚合在 `if(pInv)` 外
- [x] **CTP TD `OnRspQryInstrumentCommissionRate` `bIsLast` 聚合**：等到 `bIsLast` 再 `OnRtnQueryResult`；`pInstrumentCommissionRate` 判空后写费率并 `set_succeed(true)`；末包 `ErrorID!=0` 时 `set_succeed(false)` + `PLOUTUS_LOGW`
- [x] **CTP TD 查询 `ErrorID` 统一处理**：末包检查 `pRspInfo->ErrorID`；失败 `fail_query_rsp` 结束查询；`query_position_t` / `query_customercapital_t` 增 `succeed`；`trade_server` 区分查询失败 vs 真空仓
- [x] **查询 buffer 成员竞态**：CTP `exchange_imp_t` 按 `request_id` 独立 pending map（DEPTH/INSTR/COMMISS/POSITION/CUSTOMERCAPITAL/PLACEORDER）；SPI 末包 `take_pending` 后交付；`fail_query_send` 经 `clear_pending_query_context` 清理
- [x] **Python `query_result_failed()`**：[`prc.py`](src/python/scripts/prc.py) / [`callback.py`](src/python/scripts/callback.py) 在 POS_STS / CUSTOMERCAPITAL 回报前检查 `succeed=false`；[`query_dumper_t`](src/core/pricer/query_dumper_t.cpp) 跳过失败 append；示例注释对齐
- [x] **`td_exchange_imp_t` 默认分支 `assert(0)`**：[`td_exchange_imp_t.h`](src/core/exchange/ftdc/td_exchange_imp_t.h) 不可达/未知分支改 `PLOUTUS_LOGE`（`send`/`OnRtnQueryResult`/`do_get_td_id`/`do_td2proto_result`/`fail_query_send`）；`do_find_order_and_result` 修复 `rit->second`；移除 `assert.h`
- [x] **`demo_oes_md_dump`**：对等 `oes.py`；`PLOUTUS_OES_MD_*` 环境变量
- [x] **L2 柜台 Python 最小示例**：`adapter_md_dump.py` + `sipui.py` / `remd.py` / `gxmd.py` / `gxl2p.py` / `dcel2.py` / `oescap.py` / `ustpl2.py`；`oes.py` 改环境变量（无硬编码凭证）
- [x] **示例覆盖率（12 适配器最小 Md 接入）**：[ADAPTERS.md](docs/ADAPTERS.md) 矩阵示例列已齐；C++ 对等 demo 见 [cpp/README.md](src/examples/cpp/README.md)
- [x] **`losswin_handler` / bridge 生产修复**：`losswin_handler_t` 订阅/撤单路径死锁；`bridge::regression_t` `feed` / `spit()` 链路对齐实盘
- [x] **`regression` / `bridge` 单测收尾**：`[regression][stop]` 含 `NEXT_TICK_TOP`、bridge `spit()` 解析 `place_order_t`；[`tests/README.md`](tests/README.md) 专节与 CI 标签同步
- [x] **Copyright 2026 Hvate**：strategy / trade / bridge 核心 6 组 + `symbol_info_process.py`、`tool.py` 等示例工具头统一
- [x] **示例文档同步**：[`src/examples/README.md`](src/examples/README.md) 移除 P2 缺口节、**38** 个 C++ demo、Python 显式 `from ploutus import …`；[`cpp/README.md`](src/examples/cpp/README.md)、[`BACKTEST.md`](docs/BACKTEST.md) demo 计数 **38**
- [x] **RPM 打包进 CI**：`.github/workflows/ci.yml` 步骤「RPM smoke」+ [`scripts/build-rpm-smoke.sh`](scripts/build-rpm-smoke.sh)；见 [`packaging/README.md`](packaging/README.md)
- [x] **文档断链与过时引用**：移除 `get_contract_query_config.py` 断链（由 [`query_contract.py`](src/examples/python/live/query_contract.py) 覆盖）；[`E2E_PIPELINE.md`](docs/E2E_PIPELINE.md)、[`ZMQ.md`](docs/ZMQ.md) CTP JSON → `config/ctp_config.example.json`；[`LEARNING.md`](docs/LEARNING.md) RPM 说明改为已落地
- [x] **`strategy/*.py` 去 star import**：[`src/python/scripts/strategy/`](src/python/scripts/strategy/) **11** 个文件改显式 `from ploutus import …`（无 `import *`）；见 [`docs/PYTHON_MIGRATION.md`](docs/PYTHON_MIGRATION.md) P0
- [x] **cpp/README CTP 配置路径**：[`src/examples/cpp/README.md`](src/examples/cpp/README.md) 统一 `config/ctp_config.example.json` / `PLOUTUS_CTP_CONFIG` 说明
- [x] **CI 增加 C++ demo 烟测**：`.github/workflows/ci.yml` 主构建后增量 `-DPLOUTUS_BUILD_CPP_EXAMPLES=ON` + 3 个 backtest 目标 + `bash scripts/run-cpp-demos.sh backtest`；[`run-cpp-demos.sh`](scripts/run-cpp-demos.sh) bash 4.2 / `config/` 路径修复
- [x] **RPM 产物安装验证**：CI 上传 `build/dist/*.rpm` artifact；[`scripts/verify-rpm-install.sh`](scripts/verify-rpm-install.sh) 假根 `rpm -ivh --nodeps` + `import ploutus` / `ploutus.c_mod` 烟测（`continue-on-error`）；见 [`packaging/README.md`](packaging/README.md)
- [x] **柜台 TD 查询补齐（XTP）**：[`ADAPTERS.md`](docs/ADAPTERS.md) 矩阵 — **XTP** Pos·Cap·Ord；无 Td API 项（XTP Comm/Instr 等）标 ❌
- [x] **文档滞后修复（query 矩阵 + 单测计数）**：[`VENDOR_SDK.md`](docs/VENDOR_SDK.md) XTP query 矩阵与 ADAPTERS 一致；各文档单测计数与 [`tests/README.md`](tests/README.md) 同步
- [x] **`time/` 模块修复与单测**：`calendar_time_t` 比较运算符 + `[calendar]` 用例；`set_trading_hours` 重入时清空 day/night/force_flat；Python/C++ 对齐（`in_trading_hour` envelope、`in_force_close`、`nano_in_day`）；`clock_nano_to_string` + `regression_t` 日志格式化；`is_day()` 简化；`clock_range_t` `set_range`/`nano_in_day` 校验与构造一致性；Python `ClockRange` 与 C++ 对齐；envelope 自动扩展覆盖全部 session；新增/扩展 `[trading_hours]`、`[clock_range_t]`、`[utils]` 单测
- [x] **C++ 头文件规范（版权 + 描述）**：`src/`、`tests/` 业务 `.h`/`.hpp` 统一 `2026 Hvate` + `All rights reserved.` + 类/文件职责描述；`*/` 后**不**空行，紧接 `#ifndef`；脚本 [`scripts/add-header-comments.py`](scripts/add-header-comments.py)、[`scripts/format-header-blank.py`](scripts/format-header-blank.py)
- [x] **C++ 排版规范固化**：继承冒号 ` : public`、访问说明符缩进、匿名/嵌套 `namespace`（`{` 后无空行、`} // namespace`）、函数/`if` 空行等；规则 [`docs/CPP_STYLE.md`](docs/CPP_STYLE.md)、[`AGENTS.md`](AGENTS.md)；范本 [`tests/backtest/bridge_regression_smoke_test.cpp`](tests/backtest/bridge_regression_smoke_test.cpp)、[`tests/md/md_fake.h`](tests/md/md_fake.h)
- [x] **C++ 格式化脚本与 CI**：[`scripts/format-cpp.py`](scripts/format-cpp.py) 批量应用；[`scripts/check-cpp-format.py`](scripts/check-cpp-format.py) / [`scripts/audit-cpp-format.py`](scripts/audit-cpp-format.py) 审计；共享排除 [`scripts/cpp_format_common.py`](scripts/cpp_format_common.py)（**第三方 SDK 不管**：`thirdparty/**`、`adapters/*/v*/include/**`、`sipui_*/**`、`fakeit.hpp`）；CI 增 `check-cpp-format.py` 步骤
- [x] **格式化脚本缺陷修复**：`format-inherit-colon.py` 误把基类名拆到下一行 → 新增 [`format-fix-inherit-dup.py`](scripts/format-fix-inherit-dup.py) 全库清理；`class`/`struct` 声明行与 `{` 缩进不一致 → [`format-fix-class-brace-indent.py`](scripts/format-fix-class-brace-indent.py)（约 **126** 处）；`tests/strategy/regression_smoke_test.cpp` 等单测对齐范本
- [x] **只有一条单行语句的 if 写成一行**：`if (cond) return x;`、`if (cond) continue;`、`if (cond) add(x);` 这类不再拆成 4 行花括号块；拼起来超过 160 列、条件跨行、块里是嵌套语句或带花括号、前后有 `else` 的不合并，行尾注释保留。新脚本 [`format-if-single-line.py`](scripts/format-if-single-line.py) 已接进 `format-cpp.py`，`check-cpp-format.py` 同步检查；全库合并约 **900** 处。规则见 [`docs/CPP_STYLE.md`](docs/CPP_STYLE.md)「只有一条语句的 if 写成一行」
- [x] **`remd` 构建修复**：[`src/adapters/remd/md_exchange_t.cpp`](src/adapters/remd/md_exchange_t.cpp) — `using namespace mds;` 移至 `namespace mds { … }` 块之后，消除命名空间遮蔽
- [x] **`bridge` 单测扩充**：smoke 之外有 [`bridge_regression_feed_test.cpp`](tests/backtest/bridge_regression_feed_test.cpp)（弱信号/`spit` 消费/链式 `signal.more`/仅行情/ORD_STS）、[`bridge_regressionv3_smoke_test.cpp`](tests/backtest/bridge_regressionv3_smoke_test.cpp)（外接 Ss+`td_sim` 委托）、[`bridge_t_aggregate_test.cpp`](tests/backtest/bridge_t_aggregate_test.cpp)（PnL/lastupdate 聚合）；`[bridge]` 标签共 **14** 例
- [x] **Ts 结构**：`trade_server_t` 编排 `rule_chain_t`（准入规则链：价格限制 → 开平方向和可平量 → 持仓上限 → 保证金 → 自成交）+ `order_ledger_t`（唯一权威账本）+ `order_router_t`（回报路由）；行为与契约见 [`docs/TRADE_SERVER.md`](docs/TRADE_SERVER.md)，单测 `./ut "[trade_server]"`
- [x] **`src/core/trade/TODO.md` 合并**：模块内 TODO 并入根 `TODO.md`
- [x] **凭证 `.gitignore`**：`config/ctp_config.json`、`config/ploutus.json`、`config/template.json` 均已忽略且不再跟踪；模板 [`ctp_config.example.json`](config/ctp_config.example.json) 随仓库提供
- [x] **`docs/PRICER_TYPE.md`**：`pricer_type` 枚举专篇（各模式定价/`exec_mode` 适用范围）；与 [`SIGNAL_TO_ORDER.md`](docs/SIGNAL_TO_ORDER.md)、[`CONFIG.md`](docs/CONFIG.md) 交叉链接
- [x] **`SIGNAL_TO_ORDER.md` `exec_mode` 节**：四种定价模式对比、`take_md_logic` 换向行为、与 [`PRICER_TYPE.md`](docs/PRICER_TYPE.md) 适用范围
- [x] **删除联调工具 `delay_test_t` / `test_place_order_t`**：两个类及其依赖一并移除——`demo_place_order`、`tests/strategy/delay_test_smoke_test.cpp`、Python `prc.DelayTester`（C 接口 `new_delay_tester`）。Python `Tcon.test_place_order`（td_console 多线程报单）与此无关，保留
- [x] **策略账本地权威**：`position_monitor_t` 仅按 `PLC_ORD` / `ORD_STS` 增量维护 `current_position` / `theo_position`；不向 Ts 查 `strategy_position` / `strategy_inflight_volume`
- [x] **删除名表与平仓接口**：删 `register_strategy` / `get_strategy` / `warn_if_unregistered_receptor` / `strat_name2strat_`，以及 `close_position` 整条链路（含 C ABI / Python binding / `explicit_direction`）；pricer 层 `dynamic_pointer_cast<trade_server_t>` 归零
- [x] **配置校验 fail-fast**：`strategy_parser_t::require_param()` 替代散点 `assert`，缺失参数 LOGE + throw；修复 `group` 继承读取的递归隐患
- [x] **回报路由终态清理**：`order_router_t::route()` 在 `done()` 后 erase receptor
- [x] **移除 DFITC 适配器**：删 `src/adapters/dfitc`（XSPEED 行情 / L2 / X1 Td）、`include/ploutus/dfitc`、`demo_dfitc_md_dump` / `dfitc.py`、`PLOUTUS_BUILD_DFITC` 及 Python 绑定分支；Md type 2/3、Td type 2 空出不复用
- [x] **行情 tick 按合约保序**：`lf_thread_pool` 队列为 FIFO；`dist_thread_pool::notify_task(key, task)` 按合约哈希固定 worker；FTDC 行情、ZMQ / AMQP 行情按 key 分发
- [x] **多路行情主备 `md_merger_t`**：同一合约订阅多路行情，先到先用、去重保序，断流 / 落后告警，坏时间戳丢弃、基准污染自动恢复；见 [docs/MD_FAILOVER.md](docs/MD_FAILOVER.md)；Python 端 `mkt.MdMerger`（`new_md_merger` / `md_merger_stats`）。累计成交量优先取 `total_volume`（oescap / sipui / remd 的 `volume` 是单笔量）
- [x] **losswin 放锁后再下单**：`losswin_handler_t` 持 `mutex_` 时只把下单 / 撤单记进 `outbox_`，放锁后由 `flush_orders` 单线程按登记顺序发出（第一条回报现按 `logical_id` 绑定 pending 单，见下条）；消除与 FTDC `plc_mutex_` 的锁序环（TSan 2 处 lock-order-inversion → 0）。顺带修 `terminate` 遍历 `records_` 时 `stop_order_nolock` 删元素导致的迭代器失效；测试 `losswin handler does not hold its lock while sending orders`
- [x] **第一条回报按 `logical_id` 认领**：`order_handler_t` 发单时取本 handler 内唯一的 `logical_id`，Ts 在每条回报里带回（本地拒单 `make_reject_result` 带、柜台回报不带时账本 `apply_report` 按下单请求补）。未确认单改成小数组（预留 16，顺序查找，发单不分配），`cancel_all_orders` 逐张标记；`losswin_handler_t` 的 pending 表按 `logical_id` 存，发不出去的单当场删除。原先按回报先后对，Ts 本地拒单越过前一张单的柜台确认时会把补撤 / bracket 绑错单。回报不带号时退回按先后，WARN 一次。测试 `a later order confirmed first does not take the pending cancel`、`ignores a late report of an order already confirmed`、`losswin handler binds reports by logical_id when they arrive out of order`
- [x] **发单前取柜台单号**：Td 实现 `order_ref_source_i`（CTP）时，Ts 写流水前先预取 OrderRef 和会话，绑进账本、写进 `place_order_t.td_ref`，`place` 行带 `td_id` / `session` 只落盘一次，NEW 回报不再补 `bind` 行和第二次 `fdatasync`。发出后、NEW 处理前崩溃的单，重启后也能按单号在柜台找到。CTP 适配器对乱序或上个会话取的号本地拒单。旧流水（`bind` 行）照样读。测试 `trade_server journals a reserved Td order id with the place line and writes no bind line`、`restart adopts an order sent just before a crash when its Td order id was reserved`、`ctp td: a reserved order ref is sent as the OrderRef, out-of-order or stale ones are rejected locally`
- [x] **账本单号映射去重**：删掉 `order_ledger_t` 的 `td_ids_by_ts_id_` 和只有单测在用的 `find_ts_id`；Ts → Td 方向直接用在途记录里的 `td_id`，只留 Td → Ts 一张表挡重号。每条回报的 `bind_ids` 对已绑定的单只核对一次字段，不再查两张表、写两次
- [x] **订单流水按 CTP 交易日命名**：`td_session_t` 新增 `trading_day`，FTDC 交易模板登录成功时经 `do_login_trading_day` 取交易日随 `LOGGED_IN` 推出（CTP 取 `TradingDay`，夜盘属于下一个交易日）；Ts 新增 `open_daily_journal(dir, account, wait)`，等登录给了交易日再打开 `orders_<账户>_<交易日>.log`，`demo_ctp_live` 改用它（等待秒数 `PLOUTUS_TD_LOGIN_WAIT`，默认 60），策略拿到的交易日也换成 CTP 的。进程跨交易日运行时，重新登录推来新交易日就换到新文件，报单 / 撤单笔数从新文件算起（`account_guard_t::start_trading_day`），当日盈亏等下一次资金回报重算，停止交易状态不变。依赖柜台换交易日时断开重登，要在 SimNow 上核实。单测 `./ut "[td_session]"`
- [x] **`regression_t` 按 pricer 类型拆分**：每种 `pricer_type` 一个 `pricer_mode_t` 子类（`src/core/pricer/strategy/modes/`），参数读取与交易逻辑放在一起；`regression_t` 只留公共状态、风控、订单链，`pricer_type` 分支只在 `pricer_mode_t::create` 一处；FAST 的快照与在途标记在 `fast_mode_t`；只更新交易状态的模式用默认 `on_result`。`pricer_mode_golden_test.cpp` 覆盖 13 种模式，逐笔下单 / 撤单 / 成交 / 状态与 `tests/strategy/golden/*.txt` 一致。未知 `pricer_type` 抛异常；`SAME_TICK_PATS` 读 take 参数（`take` / `low_take` 必填）；`param_` / `market_data_` 构造时初始化
- [ ] **回放样例累计量会回退**：`demo_generate_replay_sample.cpp` 里 `cum_vol = (i+1)*vol_delta` 不单调（2,6,12,20,10…），`total_volume` 应为逐笔累加；改它会变 `rb20161111.new` 与 CI 回放基线，待定

## 短期可做

> 本节仅列 **仍开放** 项。

- [x] **示例默认 conf 目录**：Python `ploutus_env.config_dir()` / `config_path()` 与 C++ `demo_common.hpp::config_dir()` 默认仓库根 `config/`（C++ 相对路径按 cwd → 仓库根解析，从 `build/bin/` 运行也能找到）；C++ `replay_dir()` 不再跟着 conf 目录走，默认 `src/examples/python/replayed_futures`，与 Python 一致；恢复 `demo_model_dumper` 用的 `src/examples/cpp/fixtures/model_dumper/strategy_info.conf`；文档里 `PLOUTUS_CONFIG_DIR=src/examples/python` 的写法全部去掉
- [x] **注释规范**：[`docs/CPP_STYLE.md`](docs/CPP_STYLE.md) 新增 §注释：一律中文；头文件接口用 `/** */`，实现和函数体内用 `//`，成员变量行尾 `//`；`.cpp` 和单测也写版权块与职责描述；`@param` 名字与形参一致。`src/core/time/` 与 `tests/time/` 已按此改
- [ ] **其余模块按 §注释 统一**：目前只改了 time 模块；其他模块中英混写、`/** */` 与 `//` 混用、部分 `.cpp` 缺职责描述、`@param` 与形参对不上，按模块逐个改
- [x] **目录划分第 1 步：实盘 / 回测分开（搬文件）**：录播与仿真 Td（`md_replayer_t`、`td_sim_i`、`td_market_t`、`td_pats_t`、`td_rander_t`）从 `core/exchange/` 移到 [`core/backtest/exchange/`](src/core/backtest/exchange/)，`core/bridge/` 移到 [`core/backtest/bridge/`](src/core/backtest/bridge/)，命名空间不变；仓库内 include 全部改成 `ploutus/backtest/...`，旧路径留转发头；对应单测并入 [`tests/backtest/`](tests/backtest/)；C++ / Python 示例按 `live/`、`backtest/`、`adapters/`、`tools/` 分子目录（共用头、`ploutus_env.py`、录播目录留在根下）；索引见 [`src/core/backtest/README.md`](src/core/backtest/README.md)
- [x] **目录划分第 2 步：清理**：`tick_dumper_t`、`query_dumper_t`、`cond_trader_t`、`callback_*`（原 `pricer/`）和 `td_console_t`（原 `core/console/`）移到 [`src/core/tools/`](src/core/tools/)，头文件写 `#include <ploutus/tools/...>`，命名空间不变；`bridge::regression_t` 改名 `bridge::regression_host_t`，不再和 `pricer::strategy::regression_t` 同名；删掉第 1 步留下的转发头（`core/exchange/` 下 5 个、`core/bridge/` 下 6 个）和 `include/ploutus/{bridge,console}` 链接；`include/ploutus/{ctp,rem,ustp,xtp,oes}/` 的旧副本换成指向 `src/adapters/<柜台>/` 的符号链接。`core/fix/` + `pricer/broker_t.*` 保留（见「长期 / 按需」的 FIX 收尾项）
- [ ] **目录划分第 3 步：拆 CMake 库**：`ploutus_core` 拆成核心 / 实盘（含 adapters）/ 回测三个库，`libploutus.a` 暂留为汇总目标；除 CTP 外的适配器默认 OFF（需本机验证构建命令和 Python 打包）
- [ ] **目录划分第 4 步：config 拆分**：带账号密码的 `ctp_config.json`、`ploutus.json`、`template.json` 挪到 `config/live/`（仍不进 git），同步改文档和默认路径
- [ ] **录播样本合约与示例 conf 对不上**：`demo_generate_replay_sample` / `generate_replay_sample.py` / `run-cpp-demos.sh` 默认 rb1705，`config/symbol_list.conf` 把 rb 映射到 rb2610，策略和因子订阅不到样本行情：`demo_model_dumper` 写不出数据（退出码 1），回测类 demo 不下单。生成样本时设 `PLOUTUS_REPLAY_CONTRACT=rb2610` 可绕过。改默认合约会动 CI 回放基线，待定
- [x] **仓库内明文柜台凭证清理**：`config/ctp_config.json`、`ploutus.json`、`template.json` 已 `git rm --cached` 并加入 `.gitignore`；示例脚本和 [`tool.py`](src/python/scripts/tool.py) 不再写账号，改为 [`ploutus.accounts`](src/python/scripts/accounts.py) 按名字从本地账号文件（权限必须 600，C++ demo 加载也检查）或 `PLOUTUS_ACCOUNT_<名字>_<字段>` 环境变量取；旧账号用 [`scripts/migrate_accounts.py`](scripts/migrate_accounts.py) 从历史提交搬进本地文件；`generate_live_configs.py` 密码不回显、打印遮掉、写 600（见 [`docs/CONFIG.md`](docs/CONFIG.md) §ctp_config.json）。**未做**：git 历史未改写，旧密码仍在历史和远端里，须到柜台改密码

---

## Trade 模块改进 backlog

> 本节记录 Ts 与策略订单链的改进项；专篇见 [`docs/TRADE_SERVER.md`](docs/TRADE_SERVER.md)。

### P1（行为 / 正确性）

- [x] **成交后 `margin_budget` 口径复核**：已复核，口径自洽：开仓按委托价累计持仓保证金，平仓按比例释放、平完归零；在途开仓按剩余量 × 委托价估值，无在途时估值归零；合约占用取「多头持仓 + 在途买开」与「空头持仓 + 在途卖开」中较大的一边。`tests/trade/order_ledger_invariant_test.cpp` 用 20 组随机种子、每组 400 步（开仓 / 平今 / 部分成交 / 撤单 / 反手）逐步对照独立模型；累计量不自洽的终态回报按既有设计拒收、保留在途占用，等自洽终态到达再释放（见用例 "invalid terminal reports leave the order and its reservation active"）
- [x] **ACCEPT 前也能撤单**：`order_handler_t::upsert_order` 在 ACCEPT 和任何未完结回报上登记 / 更新挂单（保留撤单中标记）。CTP 进场即部分成交时首条带 OrderSysID 的回报就是 `PARTIAL`、成交回报也可能先到，这类订单同样在表里、能撤；撤不在表里的单记 WARN。见 `tests/strategy/order_handler_test.cpp` "can cancel an order whose first report is PARTIAL"

- [x] **`types::market_data_t` 整条 tick 一致读**：字段是独立 atomic、md 线程逐字段写，读方要防止拿到新旧两条 tick 拼起来的盘口。用 seqlock（`seq`、`begin_update` / `end_update`、`snapshot()` / `copy_from()`，全 seq_cst 无 fence，TSan 可查）：`md_cacher_t`、`td_pats_t`、`td_console_t` 整条写；`regression_t` 在持策略锁的 PUB_MKT / PUB_SIG 入口把共享行情一致拷到私有副本 `market_copy_`，各模式读副本（ACK_MKT 只清副本的时间戳）；`order_handler_t` / `losswin_handler_t` / 两个 dumper 在定价、止盈止损判断、落盘处取快照。见 `tests/core/market_data_test.cpp`

- [x] **行情工作线程默认数**：zmq、amqp 及 gxl2p / dcel2 / oescap / gxmd / ustpl2 / sipui / remd / oes / xtp 行情接口默认 0 = 按 CPU 核数（`ploutus::utils::resolve_worker_count`，取不到核数时为 1），与 CTP / USTP / REM 一致。显式传入的线程数照用
- [x] **TSan 误报清零**：md_merger 测试里 glibc `tzset` 的 3 条误报（libc 内部锁 TSan 看不到）用 `tests/tsan_suppressions.cpp` 内置抑制；全量 ut 在 TSan 下 0 告警。用法见 `docs/CATCH2.md` §3.4

- [x] **终态回报对不上账本**：打 ERROR 并带明细，订单进入待核对表，经 `order_recovery_i` 每三秒轮询向柜台查单，约每分钟重复报 ERROR；`unresolved_orders()` 查看待核对订单，`force_complete_order()` 人工结单（C++，Python 尚未绑定）。见 `docs/TRADE_SERVER.md`「终态回报对不上账本」与 `./ut "[reconcile]"`
- [x] **反手拆单**：开仓单遇反向持仓、单一方向平不完整笔时，`direction_rule_t` 按 `close_order` 把单拆成平仓段 + 开仓段（显式 `CLOSE` 拆成平昨 + 平今）；`max_size` 和保证金只按开仓段算，`max_net_size` 按整笔。Ts 每段发一笔子单，回报汇总成一笔父单给策略，撤父单撤所有还挂着的子单，子单全被拒才整单报 `REJECT`。同时更正 `close_order` 文档：`2` 是先平昨、`3` 是先平今。见 [`docs/TRADE_SERVER.md`](docs/TRADE_SERVER.md) §开平方向与反手拆单、`./ut "[split]"`。已知限制：`0` / `1` 保证金够时仍锁仓不拆；反手一次 2～3 笔报单，撤单也逐笔撤，报撤单次数增加；进程重启后按子单逐笔接管，不再汇总成父单
- [x] **风控配置注入**：账本和规则链只认 `risk_config_t`（`risk.conf` 解析结果），不读全局配置；`new_trade_server_with_config(td, source)` 让一个进程里的多个 Ts 各用一份配置（如 `risk_config_t::from_file`）。`./ut "[risk_config]"`
- [x] **Ts 拆分**：工作线程和定时任务抽成 `actor_t`（命名定时任务：持仓快照重查、资金对账、待核对查单），拆单父单抽成 `split_order_t`，`trade_server_t` 按职责拆成 snapshot / recovery / split / reconcile / guard / session 几个源文件；`direction_rule_t` 的开平决策拆成小函数。`./ut "[actor]"`、`./ut "[split]"`
- [x] **账户级关卡**：`account_guard_t` 在规则链之后检查：按合约本交易日报单 / 撤单笔数上限（`max_orders` / `max_cancels`，撤单本身不拦，计数写进订单流水、重启后接着算）、当日亏损熔断（`max_daily_loss`，按资金回报的平仓盈亏 + 持仓盈亏 − 手续费）、人工 `halt_trading` / `resume_trading`（撤全部挂单，只放行纯平仓）。新拒单码 `EXCEED_ORDER_LIMIT` / `EXCEED_CANCEL_LIMIT` / `TRADING_HALTED`。见 [`docs/TRADE_SERVER.md`](docs/TRADE_SERVER.md) §账户级关卡、`./ut "[account_guard]"`
- [x] **柜台连接状态进消息模型**：新消息 `TD_SESSION`（`td_session_t`）和可选接口 `td_session_source_i`，CTP 在连上前置、登录成功 / 失败、断线时推送。Ts 未登录期间拒新单 `TD_DISCONNECTED`，重新登录后把在挂的单逐笔向柜台查一遍并再查资金，状态转给下过单的策略；`order_handler_t` 断线期间暂停下单。见 [`docs/TRADE_SERVER.md`](docs/TRADE_SERVER.md) §柜台连接状态、`./ut "[td_session]"`
- [x] **Python 绑定停止交易 / 账户状态 / 柜台连接状态**：`mkt.Ts.halt_trading(reason)` / `resume_trading()` / `account_status()`（dict）/ `td_session_state()`（`Ts.TD_LOGGED_IN` 等常量）；`callback_trader_t` / `callback_pricer_t` 把 `TD_SESSION` 转给 Python，`CallbackTrader` / `PricerX` 的 `recv` 收到 `td_session_t`。`./ut "[callback]"`
- [ ] **涨跌停价从 CTP 行情取**：IOC 按对手价 ±2 跳报价，贴近涨跌停时价格出界，被交易所拒单；策略下一次计算又发，反复被拒会耗掉 `max_orders` 额度和交易所报单笔数。应从 CTP 行情（`UpperLimitPrice` / `LowerLimitPrice`）拿当日涨跌停，策略报价截到界内，Ts 规则链对界外价格本地拒单
- [ ] **Python 绑定 `unresolved_orders` / `force_complete_order`**：运维从 `mkt.Ts` 查看待核对订单、人工结单，目前只有 C++
- [x] **`demo_live_trading_system` 退出时偶发段错误**：原因是 `main` 返回时 Ts 队列里还有下单，命令持有的 `order_handler` 又持有 Ts 的最后一个句柄，Ts 在自己的工作线程上析构只能 detach，进程析构全局配置时它还在下单。新增运行时层 `src/core/runtime/`：`actor_t` 从 `trade/` 迁入，新接口 `i::lifecycle_i::shutdown()`，`engine_t` 登记 Md / Td / Ss / Ts / 策略并按 策略 → Md → Ss → Ts → Td 关停、在调用线程上 join。Ts、`regression_t`（含 FAST 模式）、`md_replayer_t`、`md_merger_t`、Ss、FTDC 行情 / 交易模板和 15 个适配器、回测 bridge 都实现了 `shutdown()`；FAST 模式不再每单起一个 detach 线程，改用自己的 `actor_t` 定时执行。C++ demo 和 Python 示例改用 engine，Python 新增 `mkt.Engine`、`Ts.wait_idle()` / `Ts.shutdown()` 和 `atexit` 兜底。demo 连跑 30 次 0 次崩溃（之前 20 次崩 12 次）。见 [`src/core/runtime/README.md`](src/core/runtime/README.md)、`./ut "[engine]"`、`./ut "[shutdown]"`
- [ ] **OES 行情适配器的回调线程不归 `shutdown()` 管**：`_spi_i` 自己起的行情 / 订阅回包线程仍只在 `_spi_i` 析构时 join，`oes::md_exchange_t::shutdown()` 只停 FTDC 模板那一层
- [ ] **回测 bridge 同步驱动策略、Ts 却是异步的**（待查）：`bridge_marketdata_t` / `regression_fast_t` 同步把行情推给策略后立刻 `process_orders()`，中间没有等 Ts 把单发到仿真柜台，成交可能依赖线程时序
- [ ] **多账户同时下单的缺口**：C++ 侧已能一个进程开多个 CTP 账户（流文件按账户分目录、`run.accounts` 入口，见「近期完成」），还剩：① Python `mkt.Ts` 只能用全局 `risk.conf`（C++ 可用 `new_trade_server_with_config`），`total_margin` / `max_daily_loss` / 启动持仓是按账户的；② 没有跨账户视图：风控限额、亏损熔断各账户各算，不汇总；自成交检查只在一个 Ts 内（同一实控人的多个账户有合规问题）
- [x] **`include/ploutus/{ctp,rem,ustp,xtp}/` 下的柜台头文件是旧副本**：已换成指向 `src/adapters/<柜台>/` 的符号链接（`oes` 一并处理），和源码保持一致
- [x] **`demo_ctp_common.hpp` 没有 demo 引用**：已删除
- [x] **其他柜台的连接状态**：REM / USTP / XTP 的对外类实现 `td_session_source_i`，转到 FTDC 模板的 `set_session_receptor`，Ts 能收到它们的 `TD_SESSION`
- [x] **XTP 断线后重新登录**：FTDC 交易模板新增重连线程和钩子 `needs_reconnect()` / `do_reconnect()` / `reconnect_delay()`：首次登录成功后起线程，断线后按 1 秒起翻倍、最多 30 秒的间隔调 `do_reconnect()`，直到重新登录成功或 `shutdown()`。XTP 的 `do_reconnect()` 重新 `Login` 并换上新 session。登录请求没发出去（`ReqUserLogin` 返回非 0、CTP 认证失败）推 `LOGIN_FAILED`。`./ut "[reconnect]"`
- [ ] **REM 断线后不重新登录**（实盘只用 CTP，暂缓）：SDK 没说会自动重连。做法：`needs_reconnect()` 为真，`do_reconnect()` 先 `DisConnServer` 再 `ConnServer`；`OnConnection` 带错误码按断线处理；本地主动断开（`LOCAL_DISCONN_SERVER`）不算断线
- [x] **FTDC 行情模板断线后重新订阅**：之前行情 API 重连、重新登录后不再订阅，那一路一直没有 tick（`md_merger_t` 里「故障那一路恢复后自动重新参与」实际做不到）。现在 `OnFrontDisconnected` 记下要重订阅，重新登录成功后把断线前已订阅和还在订阅中的合约分批重新订阅，不再回 `ACK_MKT`；断线期间退订的不再订阅。各行情包装补上 `OnFrontDisconnected`（XTP `OnDisconnected`、REM `OnEqsDisconnected` 转过去）。`./ut "[ftdc][md]"`
- [x] **FTDC 行情模板整理**：同一合约几个 receptor 排在「待订阅」里时只发一次订阅（之前同批重复发，在 `SubscribeMarketData` 里同步回应答的包装层还会读到已释放的合约名），交给柜台的合约名一律用本地拷贝；登录超时 / 失败时先放锁再 `Release`（之前持锁 `Release`，回调线程正等锁时会卡死）；`shutdown()` 持锁停订阅线程（不再最多空等 1 秒），之后的退订不再碰 API；登录请求字段清零、用 `copy_cstr` 拷；`md_traits::to_time` 不再每个 tick 建 `ostringstream`；日期 / 交易日字段不要求以 `'\0'` 结尾；`md_monitor_t::find_receptors` 只查不插（之前没人订的合约来了 tick 会留下空条目，下次退订时被一并退掉）。`send()` 改 switch，订阅 / 补订共用 `subscribe_batch`，去掉没用的 `md_pool_` 和私有函数的 `do_` 前缀。`./ut "[ftdc][md]"`
- [x] **FTDC 行情模板订阅应答**：① 断线后补订失败的合约原来还算「已订上」，新来的订阅直接回成功却收不到 tick，现在不再算已订上，有人再订就发给柜台、下次重新登录再补订，原来登记的 receptor 留着；补订还没回音时新来的订阅跟着补订的应答 ACK。② 原来持锁回 ACK，而且 ACK 时这个合约还在「订阅中」：receptor 在拒绝里重订会插进正在遍历的条目、没发出去就又被拒（每次都重订就死循环），在成功 ACK 里退订会在登记之前执行、退完又被登记上。现在先在锁里摘出条目、改完状态，再放锁回 ACK，成功的先 ACK 后登记，ACK 里退订的不登记；`SubscribeMarketData` 也放锁调。③ 不带合约的错误应答原来把所有批次「订阅中」的全判失败，之后别的批次真正成功的应答只记一条重复，交易所订上了却没人登记；现在只记日志。`./ut "[ftdc][md]"`
- [x] **`calendar_time_t` 时间解析提速**：每个 tick 的交易所时间都要解析，原来每次建 `istringstream` + `get_time` + `mktime`（读时区、拿 glibc 全局锁，几个分发线程会排队），约 0.8 µs。现在规整格式（`YYYYMMDD` + `HH:MM:SS[.1～15 位小数]`）直接按字符解析，当天 0 点的 `mktime` 结果每个线程缓存，约 14 ns；其余写法仍走 `get_time`。小数照旧按 double 换算，和原算法逐位一致（随机 2 万组 + 夏令时切换日 + 不规整写法，UTC / 上海 / 纽约 / 伦敦 / 豪勋爵岛时区都比过）。`./ut "[calendar]"`
- [x] **time 模块整理**：① `calendar_time_t` 转字符串（`nano_to_string`、`date_str`、`time_str`）改成手写字符，约 0.5 µs → 40 ns，与原 `put_time` 写法逐位一致（随机 2 万个时刻 + 秒 / 天 / 原点边界）；`PLOUTUS_LOGD` 的参数不开 debug 也会求值，策略里每个 tick 的 `nano_to_string` 因此便宜了。② `calendar_time_t::nano_in_day()` 原来返回 `uint32_t`，超过 2^32 纳秒（约 4.3 秒）就截断，几乎总是错的（目前没有调用方），改成 `uint64_t`。③ 时刻原点改成函数内静态量，别的编译单元在静态初始化时用到也已算好。④ 删掉没人用的 `clock_time_t`、`time_t.h` 模板和 `duration_t.h` 的 `duration_from_string` / `to_simple_string`（".05" 读成 0.5 秒、格式化会拼出 "10:00:00.5.000000"）。⑤ `trading_hours_t` 三个 `set_trading_hours` 合成一处、参数改 const 引用、查询方法加 const、删掉没用的 `current_time_`；时段写成 "9:00" 时原来按两个字符取小时得 100、日盘被归成夜盘，现在取冒号前的数字。`clock_range_t` 查询方法加 const。⑥ 注释按 [`docs/CPP_STYLE.md`](docs/CPP_STYLE.md) §注释 统一。`./ut "[calendar],[trading_hours],[clock_range_t],[utils]"`
- [x] **`nano_since_epoch()` 以 1970-01-01 本地 0 点为起点**（不影响上海 / UTC）：时区在 1970 年与现在的 UTC 偏移不同时（如伦敦、豪勋爵岛），算出来的不是本地墙钟时间，`[calendar]` 的格式化用例在这些时区下失败。改正要把起点换成 UTC 再按日期取偏移，会改变所有已存的纳秒时间戳，暂不动。**关闭，不修**：只在 1970 年与现在 UTC 偏移不同的时区出错，上海、UTC 不受影响
- [ ] **XTP / REM 行情 API 断线后不重新登录**（实盘只用 CTP，暂缓）：这两种行情 API 不自动重连，行情模板没有重连线程，重订阅用不上，那一路要重启才恢复
- [x] **FTDC 行情：receptor 抛异常会让整个进程退出**：分发线程上的 `PUB_MKT`、柜台回调线程 / 订阅线程上的 `ACK_MKT` 和拒绝都包了一层，异常记 ERROR（带合约）后接着推下一个；`ACK_MKT` 里抛的照常登记；转换抛异常就丢这一条 tick。`./ut "[ftdc][md]"`
- [ ] **FTDC 行情：重新登录失败后不再重试**：`OnFrontConnected` 里登录请求没发出去、或登录应答失败，都只记日志；连接还在就不会再来 `OnFrontConnected`，这一路一直连着却没有行情，md 也没有状态推送。CTP 行情前置基本不校验账号，概率低。做法：订阅线程每秒醒来时，连着但没登录就带退避重发登录
- [x] **FTDC 行情：慢 receptor 拖住所有合约**：仍是不丢 tick 的取舍（队列满了柜台回调线程等空位），但先用不阻塞的 `try_notify_task` 投，投不进去才阻塞，阻塞前记 WARN（每秒最多一条，带这期间满了几次），等了 1 秒以上再记一条带时长的。`dist_thread_pool` / `lf_thread_pool` / `container_monitor` 新增 `try_notify_task` / `try_push_back`，任务一路移动不再拷贝。`./ut "[ftdc][md]"`、`./ut "[lf]"`
- [x] **FTDC 行情：同一合约几个 receptor 各拷一份原始结构、各转换一次**：改成一个 tick 一个任务（带这个合约的 receptor 列表），分发线程上转换一次，按登记顺序推，顺序不变。`./ut "[ftdc][md]"`
- [x] **FTDC 行情分发换成 SPSC 无锁队列**：自研 `thirdparty/spsc/spsc_new.h` 原样引入；新 `utils/spsc_dispatch_pool.h` 每个分发线程一条队列（1024 条），CTP 行情回调线程是唯一生产者，按合约哈希推进固定分发线程，同一合约保序；推不进去仍是等空位、不丢 tick，WARN 照旧。分发线程没活时的等法由 `md_dispatch_options_t::spin_us` 定：0（默认）马上睡，大于 0 先忙等再睡，小于 0 一直忙等（要配隔离核）；睡下 / 叫醒用全屏障配对，不漏叫醒。找 receptor 挪到分发线程上，队列里只放原始行情和收到时刻。CTP `md_exchange_t` 新增带 `md_dispatch_options_t` 的构造函数。`resolve_worker_count` 移到 `utils/worker_count.h`；`dist_thread_pool` 仍给 ZMQ / AMQP 行情用。`./ut "[spsc],[ftdc][md]"`
- [x] **一个进程开多个 CTP 交易账户**：① CTP 交易流文件原来都写在当前目录，私有流按断点续传订阅，两个账户共用会互相覆盖续传位置；现在按账户放 `ctp_flow/td_<经纪商>_<账户>/`（`ctp::td_flow_path`，构造时建目录），`td_exchange_t` 新增可指定 `flow_dir` 的构造函数。② `demo_ctp_live` 的账号文件支持 `run.accounts`：每个账户一套 Td + Ts + 订单流水，写自己的策略列表和风控文件（`risk_config_t::from_file`，启动前检查能读、是 JSON 对象），Md / Ss 共用；账户之间冲突（同一条目 / 同一账户 / 同一流文件目录 / 共用风控文件 / 同一策略）或多账户缺策略、风控文件时启动报错。旧的单账户写法不变。③ `scripts/run-cpp-demos.sh ctp` 原来以为在跑 dry-run，实际 `demo_ctp_live` 不认参数、强制实盘，会用 `/shared/ctp_config.json` 真实下单；改成始终跳过。文档里 `demo_ctp_live` 早已不存在的 `--connect` / `--strategy` 模式一并改掉。`./ut "[ctp][td],[ctp_config]"`
- [x] **JSON 库从 jsoncpp 换成 simdjson 5.4.1**：仓库自带单文件版（`thirdparty/fetch-vendor.sh --simdjson-only` / `--required` 拉取，sha256 校验，同 spdlog 一样始终 bundled，不再需要 `jsoncpp-devel`），运行时按 CPU 选实现。新模块 `src/core/json/`（`<ploutus/json/json.h>`）封装读入与取值：读入时兼容 BOM、注释、末尾逗号，重复键取后者并打 WARN，根值后有多余内容报错（jsoncpp 会忽略）；取值沿用 jsoncpp 的默认值和转换规则；`to_json` / `merged_json` 保持 `conf.dump` / `conf.merge` 原来的输出和合并规则；`writer_t` 替换 `mkt.cpp` 里的 `FastWriter`。`conf_t`、四个 conf 解析器、`risk_config_t`、CTP demo 配置、OES 行情 JSON 都已改用（OES SDK 的 `#define BOOL int` 会破坏 simdjson 的枚举，`json.h` 要先于 SDK 头文件包含）。`symbol_parser_t::get_multiplier("rb1705")` 约 1160 ns → 235 ns。顺带把偶发失败的 `trade_server shutdown drains queued orders then drops new ones` 改成确定性的（原先靠时序，Ts 先把单送到柜台时队列为空）。`./ut "[json],[conf]"`
- [x] **FTDC 行情：配置的绑核不校验**：超出 `CPU_SETSIZE` 或机器核数的核记 ERROR 跳过，全不能用就按没配置自动分；`pthread_setaffinity_np` / `pthread_getaffinity_np` 的返回值都看，失败记 WARN（线程照常跑），`spawn` 返回绑核结果。顺带：合约名按字段长度取（柜台填满不带结尾也不越界读）、API 工厂为空或返回空指针时构造函数抛异常、起线程失败先收掉已起的线程再抛、先起分发线程再起订阅线程、登录日志不再打经纪商和用户代码。`./ut "[ftdc][md]"`
- [ ] **`PLOUTUS_LOGD` 的参数总会求值**：宏展开成函数调用，`nano_to_string` 之类的参数不开 debug 也会算。改成先判级别再求值（宏之后不能再当表达式用）
- [x] **Ss 锁序环会死锁**：策略 A 交易合约 X、订了合约 Y 上的因子，X 的分发线程持 `strategy_mutex_` 退订、要拿 Y 的 `map_reducer` 锁，Y 的分发线程持这把锁批结束 ping、要拿 `strategy_mutex_`，两边互等。现在 Ss 的 `mutex_` 只改账本，`md->send`、回给订阅者的 ACK / AKU 都在放锁后做；`map_reducer` 拆成状态锁（叶子锁，订阅表写时复制）和分发锁，`add` / `del` 只拿状态锁，不等分发、不回调；`merger_t::stop` 在锁里把合并好的因子换出来、锁外推。复现场景（本地 / 非本地 × 单线程 / 多线程分发）都放进了 `./ut "[ss][lock]"`
- [x] **Ss 持锁回调订阅者**：`SUB_SYM` / `UNS_SYM` / `SUB_SIG` / `UNS_SIG` 都是「锁里记账、放锁后调 Md 和回 ACK」，订阅者在 `ACK_SIG` / `ACK_MKT` 回调里再订阅不会自锁；`calc_t` 的 `ACK_SIG` 也放到 calc 锁外。`send()` 改成 switch 分到 `sub_sym` / `uns_sym` / `sub_sig` / `uns_sig`。`./ut "[ss][lock]"`
- [x] **共享因子退订后 batcher 残留**：退订时按本策略的 `pinger_t` / `merger_t` 从 `map_reducer` 摘掉 batcher，calc 还有别人用就留着 calc；另一个策略照常收因子。`./ut "[ss][lock]"`
- [x] **signals.conf 写错 field / calc / pwr / mode 会让进程退出**：`algorithm_factory_t` 新增 `is_supported` / `try_create`，各项不认识时返回空、ERROR 日志写明哪一项；`rel` 没 `dep`、`ticksize` / `multiplier` 缺失或非正也算不支持。Ss 订阅前检查，不支持就回拒绝的 `ACK_SIG`。`./ut "[ss][config]"`
- [x] **带依赖合约的因子一边被拒后日志刷屏**：被拒后只打一条 WARN，之后的行情直接丢；已经出错或全部就绪后迟到的 ACK 不再改状态。出错的 calc / `map_reducer` 下次有人订阅时换新的重试（不再一直挂着拒绝状态）；port 和 dep 是同一合约时按合约名置位，能正常就绪。`./ut "[ss][erred]"`
- [x] **`cacher_t` 因子快照不是一致读**：`signal_t` 照 `types::market_data_t` 加 seqlock（`begin_update` / `end_update` / `snapshot()`），`cacher_t` 每个 tick 整条写 value / time / local_time；name / contract / is_accept 只在 ACK 时写，contract 是 port 合约。`regression_t`、`model_dumper_t`、`signal_dumper_t` 读快照。`./ut "[ss][cacher]"`
- [x] **FTDC 交易模板断线时在途查询一直挂着**：断线后柜台不会再回旧会话的查询，登记一直留着、发起方等不到结果。现在 `OnFrontDisconnected` 把还在等应答的查询全部按失败交付，迟到的应答忽略。`./ut "[ftdc][td][query]"`
- [ ] **USTP FAK 部分成交的订单回报**（实盘只用 CTP，暂缓）：`PartTradedNotQueueing` 把剩余量直接设成 `VolumeTraded`，只在成交回报晚于订单回报时才对；成交回报先到时剩余量算错、订单不结束。应改成和「已撤且有成交」分支一样按已累计的量扣减
- [ ] **XTP 成交 / 撤单回报记不进 Ts 账本**（股票，不在使用范围，暂不修）：订单事件的 `volume` 填累计成交量（应为本次增量），没填 `filled_volume` / `cancel_volume`，撤单时 `remain_volume` 填的是撤单量；成交回报直接丢弃。账本的累计量检查不过，订单和冻结资金一直挂着
- [x] **FTDC 模板：断线状态和同步发送失败**：`OnFrontDisconnected` 推 `DISCONNECTED` 从 CTP 适配器移进模板（REM `OnDisConnection`、XTP `OnDisconnected` 在 SPI 包装里转过去）；`do_submit_order` / `do_submit_cancel` 默认返回 API 的同步返回码，非 0 转成 `REJECT` / `CANCEL_REJECTED`，外部撤单（`EXT_ABT`）也一样。之前只有 CTP 这样做，REM / USTP / XTP 发单失败时订单一直挂在在途表。XTP 成功返回订单号，在 API 包装里换算成 0。`./ut "[ftdc]"`
- [x] **XTP 拒单事件取错误信息写反了**：`td_spi_t::OnOrderEvent` 改为有 `error_info` 才拷贝；状态是被拒却没带错误码时补 -1，模板才按拒单处理
- [x] **REM / XTP 同步撤单失败找不到原订单**：同步撤单失败时模板按发撤单前查到的柜台单号投递 `CANCEL_REJECTED`，不再依赖适配器从撤单结构里取单号；`EXT_ABT` 撤已跟踪的单同样回给原订单的接收者。`./ut "[ftdc]"`
- [x] **FTDC 交易模板与适配器的职责**：① 查询登记收进模板：模板按种类建好结果缓冲、按请求号登记，适配器回调用 `pending_result<…>` 追加、`complete_query` 收尾，模板统一交付成功 / 失败结果；删掉 CTP 6 张、XTP 3 张、USTP 1 张查询缓冲表和 REM 的共享缓冲成员，去掉只写不读的 `que2result_`。② 单号格式和解析成对放在适配器：新钩子 `do_get_local_id`（默认十进制），CTP 的 OrderRef 解析不出时为 0、不抛异常。③ 委托离开在途跟踪时调适配器的 `do_forget_order`；CTP 撤单标识改成两张有界的表（本会话在途委托按 local_id、其他会话在途委托按 OrderSysID），终态时清掉，删掉只增不减的 `id_jys` / `id_orderSysId` / `exchange_code_by_sys_id_`；`EXT_ABT` 带的 local_id 碰巧等于本会话某笔单时不再用错交易所代码。④ 模板的锁改私有，CTP 用自己的锁，登录应答经 `login_response()` 取副本。⑤ `BAT_PLC_ORD` 逐笔按 `PLC_ORD` 发（之前所有柜台都静默丢弃）；`MONEY_TRANS_ORD` 收到记 ERROR。见 [`src/core/exchange/README.md`](src/core/exchange/README.md) §5
- [x] **USTP 所有委托的 local_id 相同**：本地报单号是 16 进制纳秒串，模板按十进制解析，只取到开头的几位数字（如 `18`），所有委托撞成同一个 local_id，按 local_id 撤单会撤错单。USTP 改为按 16 进制解析，格式和解析写在一处
- [x] **USTP 持仓查询从没生效**：旧的 `do_query_action` 模板从不调用，应答又用固定的查询号；改为按请求号登记和应答
- [x] **REM 登录日志打印了认证码**：只打用户和 AppID
- [x] **CTP 交易适配器单测**：假 CTP 交易 API（`tests/adapters/ctp_stub_trader_api.h`，由 [`scripts/gen-ctp-stub-trader-api.py`](scripts/gen-ctp-stub-trader-api.py) 从 SDK 头文件生成）驱动真实适配器，覆盖登录、OrderRef、撤单标识、成交去重、跨会话回报、外部撤单、各类查询、恢复查询、断线。`./ut "[ctp][td]"`
- [x] **删除 `utils/risk_parser_t`**：Ts 改用 `risk_config_t` 后仓库内无引用，RPM 不带头文件，Python 未绑定；连同 `tests/utils/risk_parser_test.cpp` 删除（同样的解析由 `[risk_config]` 覆盖）

- [x] **zmq 帧头长度**：帧头统一为 `frame_head_t`（`uint32_t`）一处定义，`channel_t::_construct_filvec` 预留和写入的长度都取它；空前缀不对空指针 `memcpy`；接收端丢弃短于 4 字节的帧并 WARN（避免 `size - 4` 下溢）。见 `tests/middleware/zmq/channel_send_test.cpp`
- [x] **`td_rander_t` 拒单**：构造参数 `reject`（默认 0）：每单抽一次，先判拒单（NEW → REJECT，整单作撤、累计量自洽），再判撤单 / 成交；回报 `target_vo` 为委托量。Ts 能正常记账并释放占用。见 `./ut "[td_rander]"`
- [x] **Python `mkt.TdRander` 暴露拒单概率**：`mkt.TdRander(seed, pass_rate, reject_rate)`，`reject_rate` 默认 0，超出 [0, 1] 抛 `ValueError`
- [x] **`md_cacher_t` 档位变少时清多出的档位**：记住上一条写了几档，新 tick 档位变少时（如 `md_merger_t` 从五档源切到一档源，或某一边整边没有）把多出的档位清回价 0、量 0；一档源每条 tick 不多写。见 `./ut "[md_cacher]"`
- [x] **订阅者收到 ACK 时不写 Ss 缓冲**：`model_dumper_t`、`regression_t`、`signal_dumper_t` 收到 ACK_MKT / ACK_SIG 只记指针，不写时间戳（Ss 给每个本地订阅单独建 `md_cacher_t` / `cacher_t`，新建时时间戳本来就是 0）；`regression_t` 的 ACK_MKT 只清自己的行情副本。见 `./ut "[subscriber_ack]"`
- [x] **模式参数归各模式类**：每个模式类自带 `mode_param_`（`take_param_t` 等，值初始化），`bartop_mode_t` 另有 `bar_size_`；`regression_t::param_t` 只放各模式共用的 signal / bigsig 参数。golden 基线不变（`./ut "[golden]"`）

### P2（架构 / 完善）

- [x] **Ts Actor / 单写者队列**：public 入口只把命令投进 mailbox，唯一工作线程 `run()` 串行执行，`td_->send` / `receptor->recv` 不在任何业务锁内；外部并发安全。详见 [`docs/TRADE_SERVER.md`](docs/TRADE_SERVER.md) §线程与并发
- [ ] **`SUB_STR` / `ACK_STR` 字符串通道**：见下方「长期 / 按需」同名项
- [ ] **`broker_t.cpp` FIX 实验收尾**：见下方「长期 / 按需」同名项
- [x] **`EXT_ABT` 端到端 ORD_STS 路由单测**：Ts 透传见 `trade_server_test.cpp`；重启接管旧单的撤单（`order_handler_t` → Ts → `EXT_ABT` → 柜台拒撤 / 撤单完结 → Ts → `order_handler_t` → `regression_t`）见 `order_recovery_test.cpp`。补测时查出并修掉：接管旧单连续两次被拒撤，第二条 `CANCEL_REJECTED` 和第一条内容相同，被 `order_handler_t` 当重复回报丢掉，撤单中标记清不掉、不再重撤；现在每条拒撤带柜台回报时间。Td 内部 `ext2receptor_` 路由（要假 CTP API）和 Python 直接发 `EXT_ABT` 的路径仍没有单测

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

- **CentOS 7 高 GLIBCXX 适配器**：默认 OFF 已落地（见「近期完成」）；需 gxmd/gxl2p 等时 `-DPLOUTUS_BUILD_*=ON`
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
./ut "[bridge][regression]"      # bridge::regression_t feed/spit 等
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
