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
- [x] **Python 运行环境**：`scripts/run-ploutus.sh`（`LD_LIBRARY_PATH`、`PLOUTUS_HOME`）；示例 `src/examples/python/ploutus_env.py`（自 `src/examples/` 迁入 `python/`）
- [x] **公共头与 libs 布局**：`include/ploutus/` symlink、`libs/` 静态库输出约定
- [x] **CI**：`.github/workflows/ci.yml` — 全量 `build-centos7.sh`、**smoke**（`libc_mod` 加载）、**ut**（`build-ut/` + Catch2 `ploutus_ut`）
- [x] **Catch2 单测头获取**：`thirdparty/fetch-vendor.sh --catch-only`（默认 pin 1.12.2）
- [x] **清理重复 Catch 目录**：仅保留 `thirdparty/catch-1.12.2/`；已删除 `catch-1.12.1/` 并统一 CMake/脚本引用
- [x] **文档**：`README.md`、`docs/LEARNING.md`、`docs/VENDOR_SDK.md`、`CONTRIBUTING.md`、`NAMING.md`、`ADAPTERS_UPGRADE.md` 等
- [x] **TradeServer / 策略路径日志**（原 TODO「add log info」）：`trade_server_t`、`regression_t`、`order_handler_t` 关键订单/映射路径结构化日志（级别、local_id、contract）

### 近期完成

- [x] **P0 全量构建验证**：删除误生成的 `build/build/`；`build-centos7.sh` 显式 `-DPLOUTUS_BUILD_ZMQ/AMQP=ON`、相对 `BUILD_DIR` 锚定与嵌套目录检测；构建后 middleware 自检
- [x] **`get_position_config.py`**：`QueryDumper` 改为 `query_comission` / `query_position()`（与 `query_contract.py`、`query_position.py` 一致）
- [x] **CI 与本地构建矩阵对齐**：`ci.yml` 单测 cmake 与 `build-centos7.sh` 默认选项（ZMQ/AMQP ON、高 GLIBCXX 适配器 OFF）一致
- [x] **`listener.py` protobuf 路径**：生成/引用路径与仓库布局对齐
- [x] **`ver.py` `VERSION` 引号**：版本字符串常量格式修正
- [x] **`amqsvr.py` / `amqmd.py`**：`TickDumper` 级别、`Strategy` API、snake_case 重命名
- [x] **`zmqsvr.py` / `zmqmd.py`**：同上类 API/命名修复
- [x] **`query_contract.py` / `get_contract_query_config.py`**：`QueryDumper` API 对齐
- [x] **`trade_server*.py`**：`Strategy` API + `signals.conf` fixture
- [x] **`rem_trade_demo.cpp`**：迁至 `src/adapters/rem/demo/`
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
- [x] **Python 示例归位**：脚本与 conf 迁至 `src/examples/python/`
- [x] **`regression_smoke` / `bridge_regression` 冒烟**：`tests/strategy/regression_smoke_test.cpp`、`bridge/bridge_regression_smoke_test.cpp` 编入 `ploutus_ut`（CI `ctest -R ploutus_ut`）
- [x] **`regression` / `bridge` 单测基线扩充**：`regression_fixture.h`、`config_fake::init_conf_zero_risk`；策略 **9** 例（构造/symbol/强信号下单/stop×2/same_tick×3/Ts 拒单）、bridge 4 例（构造/feed tick·信号/ORD_STS/强信号）；[tests/README.md](tests/README.md) 专节
- [x] **中间件单测（条件编译）**：`tests/middleware/zmq/`、`amqp/`（`msg_t`、路由/分发）；ZMQ/AMQP 开启时链入 `ut`
- [x] **`ploutus_env.py` 运行时修复**：protobuf 交叉 import、UTF-8 头、从 `examples/` 运行自动补 CTP 等厂商 `LD_LIBRARY_PATH`
- [x] **`src/core/signal/README.md`**：Signal Server 因子架构与 `signals.conf`
- [x] **`src/core/signal/algorithm/README.md`**：12 种因子 `var` 算法专篇；与 signal/README、CONFIG、LEARNING 等交叉链接
- [x] **移除 `compat/ploutus`**：整目录删除；endian/duration/fmt 等内联或迁至 `utils/`、`time/`、spdlog/fmt、Boost
- [x] **`tests/` 重组**：按 `time/`、`core/`、`trade/`、`md/`、`signal/`、`strategy/`、`bridge/`、`utils/`、`middleware/` 分子目录；[tests/README.md](tests/README.md)
- [x] **根 `README.md` 新人阅读顺序**：MODULES → core/README → [pricer/README](src/core/pricer/README.md) → signal/README → pricer/strategy/README → LEARNING → examples/README → BACKTEST
- [x] **`trade_server_t` 单元测试**：`tests/trade/trade_server_test.cpp`（下单 id 映射、撤单 remapping、风控拒单、QUE_ORD 转发、POS/CUSCAP 去重）
- [x] **`VENDOR_SDK.md` QUERY 说明**：各柜台 `query_t` / 持仓资金查询差异、工厂 `nullptr` 行为与示例配置（§「查询（query_t）与持仓 / 资金」）
- [x] **REM 深度 `remd` 适配器 TODO**：`src/adapters/remd/md_exchange_t.cpp` 内原 L623 附近 `//TODO` 已清除；`SystemHandle` 等系统消息分支已实现
- [x] **CONFIG.md / PROTOBUF.md**：四类 JSON 配置专篇 + `msg_t`/Protobuf 协议；README / LEARNING / BACKTEST / MODULES 交叉链接；文档表补 `ZMQ.md`
- [x] **scripts/README.md / TROUBLESHOOTING.md**：构建运行脚本索引 + 常见错误排错；根 README「常见问题」指向专篇
- [x] **TRADE_SERVER.md**：`trade_server_t` / `mkt.Ts` 专篇（id 映射、风控、init_query）
- [x] **CI 回放 smoke**：[`CI_REPLAY.md`](docs/CI_REPLAY.md) + `ci.yml` Replay smoke 步骤（generate → verify → MdReplayer）
- [x] **ADAPTERS.md + md_l2_template.py**：L2/深度柜台能力矩阵、Python type 表、最小 TickDumper 模板
- [x] **tests/README.md 单测说明**：`ploutus_ut`、Catch2 标签（`[regression]`×13、`[regression][stop]`×2、`[regression][same_tick]`×3、`[bridge]`×4、`[trade_server]`×5、`[adapter][ctp|rem]`、`[fix][market_data]`、`[logger]` 等）；与 CI 对齐
- [x] **LEARNING.md C++ demo 优先重组**：Phase 0–8（demo 主线 → 源码 → bridge/Python → 单测）；交叉链接见各专篇
- [x] **ZMQ.md 详版扩充**：架构与双通道、地址与消息流、Python/C++ API、双终端 runbook、ZMQ vs AMQP、排错（原简要版已扩展）
- [x] **已移除 adapter 文档与实现对齐**：[`ADAPTERS.md`](docs/ADAPTERS.md) §「已移除适配器」与 `src/python/mkt.cpp` `fail_md`/`fail_td`；README / VENDOR_SDK 修正 assert 误述
- [x] **文档重叠整理 + demo 计数同步**：权威 banner（scripts / tests / BACKTEST / ADAPTERS / CONFIG 等）；[`bridge/README.md`](src/core/bridge/README.md)、[`pricer/README.md`](src/core/pricer/README.md)、[`LEARNING.md`](docs/LEARNING.md) Phase 0–8；根 README 精简为索引；README / BACKTEST / scripts / cpp/README demo 计数（**31**）对齐
- [x] **C++ demo 体系（`cpp_demos`，共 31 个）**：`src/examples/cpp/` — Signal 3、Query 2、bridge 2、录播/校验、cond_trader/model_dumper、pricer/strategy 专项 3、中间件 7（CTP/ZMQ/AMQP 条件编译）；**P0/P1 缺口已闭合**；`demo_ctp_live` 合并（原 live_ctp/full_pipeline → `--connect`/`--strategy`/`--full`）；`PLOUTUS_BUILD_CPP_EXAMPLES` + `scripts/run-cpp-demos.sh`；**31 目标全量可编**；**P2 待补**见 [cpp/README.md §待补](src/examples/cpp/README.md#cpp-demo-gaps)
- [x] **Signal 模块示例与文档**：Python `list_signals_conf.py`、`print_market_update_factors.py`；[`signal/README.md`](src/core/signal/README.md) §16 七步链路（含 C++ 对等 demo）已跑通
- [x] **`container_monitor` / `lf_thread_pool` 注释澄清**：LIFO 语义、`lf` 历史遗留命名、有界阻塞行为（`container_monitor.h`、`lf_thread_pool.h`）
- [x] **`lf_thread_pool::kill()` 防御性检查**：`kill()` 校验 `killed_` 回传 id、`find_if` 未命中 `assert`；`kill_all()` 无进展时 `assert` 后 break（`lf_thread_pool.h` L66–86、L105–115）
- [x] **文档路径与目录对齐（2026-06）**：全项目 24+ md 统一 `tests/`、`thirdparty/`（非 `src/thirdparty`）；README P0/P1 索引、根 README「已移除适配器」与 ADAPTERS 交叉引用
- [x] **CI `fetch-vendor` 路径修正**：`.github/workflows/ci.yml` 使用 `bash thirdparty/fetch-vendor.sh --catch-only`（修正误写的 `src/thirdparty/`）
- [x] **根 README「数据流（实盘）」**：补充 sender/receptor 模型、与回测/MdReplayer 差异、典型 Python/C++ 骨架；链至 [`SENDER_RECEPTOR.md`](docs/SENDER_RECEPTOR.md)
- [x] **`docs/SENDER_RECEPTOR.md`**：`sender_i`/`receptor_i`/`msg_t` 通信模型专篇；local/remote 订阅语义（`is_local`）与 tick→策略全链路
- [x] **默认 vendored thirdparty 构建**：`PLOUTUS_USE_THIRDPARTY=ON`（`cmake/PloutusThirdparty.cmake` 默认）；`scripts/build-centos7.sh`、根 README 第三方依赖表与 `thirdparty/fetch-vendor.sh` 路径对齐
- [x] **AMQP `rabbitmq-c` 头兼容 shim**：`cmake/rabbitmq-c-system-compat`（EL7 系统包扁平 `amqp.h`）；[`AMQP.md`](docs/AMQP.md)、[`CONTRIBUTING.md`](docs/CONTRIBUTING.md) 说明
- [x] **scripts/ 脚本对齐（2026-06）**：`bootstrap-centos7.sh`、`fetch-vendor`/`thirdparty/` 路径、`run-cpp-demos.sh` 修复；[`scripts/README.md`](scripts/README.md) 为构建运行权威索引
- [x] **C++ demo 运行时与 ZMQ 文档**：`demo_common.hpp` 路径解析（仓库根 / `build/ploutus/`）；`demo_zmqmd` 未设 `PLOUTUS_TRADING_DAY` 时默认本地当天；[`cpp/README.md`](src/examples/cpp/README.md) ZMQ runbook 扩充
- [x] **`logger_test.cpp` 迁入单测**：自 `src/core/example/` 迁至 [`tests/core/logger_test.cpp`](tests/core/logger_test.cpp)（`[logger][core]`）；删除 `example/build.sh`
- [x] **`fix/market_data/` 头补全**：`market_data_request_t`、`market_data_snapshot_full_refresh_t` 及组件头；[`tests/fix/market_data_request_test.cpp`](tests/fix/market_data_request_test.cpp)（`[fix][market_data]`）
- [x] **适配器录播级 smoke 单测**：CTP / REM 深度 tick → `market_data_t` 映射（[`tests/adapters/*_md_mapping_test.cpp`](tests/adapters/)，标签 `[adapter][ctp|rem][smoke]`；[`src/adapters/*/md_mapping_t.h`](src/adapters/ctp/md_mapping_t.h)）；SDK 未编入时 CMake 跳过
- [x] **`run-cpp-demos.sh` 分组跑 demo**：默认 `core` 串行 **24** 个离线 demo；`backtest`（3 快烟）、`replay`/`signal`/`query`/`bridge`/`pricer`、`middleware`（ZMQ/AMQP 有界 timeout）、`ctp`（dry-run）；`list` 列出分组；支持 `PLOUTUS_TRADING_DAY` / `PLOUTUS_CONTRACT`
- [x] **cpp/README §待补锚点**：显式 `#cpp-demo-gaps`，修复 `TODO.md` / README 跳转
- [x] **`regression_t::stop()` 条件逻辑修复**：`regression_t.cpp` **L946–947** 原 `!= NEXT_TICK_TOP || == BAR_INTERVAL` 改为 `&&`（`NEXT_TICK_TOP` / `BAR_INTERVAL` 停止时不撤单/平仓）；[`regression_smoke_test.cpp`](tests/strategy/regression_smoke_test.cpp) `[regression][stop]` 2 例（MR 撤 pending GFD / BAR 不撤）；`config_fake` 增 `regression.stop.mr` / `regression.stop.bar`
- [x] **`SAME_TICK_TAKER` 策略链路补全**：`PUB_MKT` → `same_tick_md_logic()`、`PUB_SIG` → `same_tick_signal_logic()`、`ORD_STS` → `take_result_logic()`；`signal_logic.h` 增 `update_cmpl_signal_same_tick`；[`regression_smoke_test.cpp`](tests/strategy/regression_smoke_test.cpp) `[regression][same_tick]` 3 例
- [x] **删除 `signal_tester_t.cpp`**：FIX 版 `tick_dumper_t` 实验已移除；未编入 `ploutus_core` 的 `.cpp` 仅剩 `broker_t.cpp`（FIX WIP，保持原状不编入默认构建）
- [x] **FTDC MD `raw_data_process` 重复调用**：`md_exchange_imp_t.h` `OnRtnDepthMarketData` 中预处理移出 `find_receptors` 循环，每 tick 只执行一次
- [x] **FTDC MD 构造/登录加固**：`login_finished_` + `wait_for(30s)`；超时/失败 `Release(phost_)` 并 `throw`；`OnRspUserLogin` 安全判 `pRspInfo`；登录成功后再起 `subscribe_thread_`（`subscribe_thread_running_`）；析构 `notify_all` + `join` + `phost_` 判空 Release
- [x] **FTDC MD `OnRspSubMarketData` 空指针**：`pSpecificInstrument==nullptr` 且有 ErrorID 时遍历 `subscribing_` fail all pending；无错误仅 WARN return
- [x] **FTDC TD 登录状态机**：`login_finished_` + `wait_for(30s)` + 失败 Release/throw；`needs_authenticate` / `do_authenticate` / `on_front_connected` 钩子；CTP 认证失败 `complete_login_attempt(false)`；`OnRspUserLogin` 判空
- [x] **FTDC TD 去成员遮蔽**：基类 `login_`/`phost_`/`request_id_`/`mutex_` 提至 `protected`；CTP `exchange_imp_t` 删除重复成员；`InterfaceProductInfo` 迁入 `set_loginreq_field`
- [x] **FTDC TD 下单/回报 P0**：`parse_order_ref_id` 十进制统一 OrderRef；SPI 判空；`handle()` 加锁查找 + `weak_ptr` 失效防护
- [x] **FTDC TD 查询发送失败回调**：`do_query_action_with_id` 返回非 0 → `fail_query_send` 推空结果并清理 `que2receptor_`；COMMISS 失败也 `recv`
- [x] **FTDC TD `request_id_` → `atomic<int>`**：与 CTP `nRequestID` 一致；`next_request_id()` 统一发号
- [x] **FTDC TD facade `make_unique`**：CTP/REM/USTP/DFITC/XTP `td_exchange_t` 实现类
- [x] **单测 `ctp_td_orderref_test`**：[`tests/adapters/ctp_td_orderref_test.cpp`](tests/adapters/ctp_td_orderref_test.cpp)（`[adapter][ctp][orderref]`）
- [x] **core / middleware 中文注释（2026-06）**：pricer/strategy、signal、trade、exchange/ftdc、bridge、interface、middleware 等模块/函数/成员说明（参照 `datum_t.h`、`order_handler_t.h`）
- [x] **`#include <ploutus/...>` 路径统一**：`src/core`、adapters、middleware 公共头对齐 `include/ploutus/` 前缀
- [x] **`include/ploutus/` symlink 补全**：bridge、conf、exchange、interface、log、pricer、protobuf、signal、time、trade、utils（维护脚本 `scripts/create-include-symlinks.sh`）
- [x] **删除 `demo_backtest.cpp`**：GBK 乱码/与 `demo_market_update_backtest` 重复；31 个 C++ demo 计数不变
- [x] **多余头文件 / `using` 清理**：`signal_logic.h`、`utils.h`、`bridge_marketdata_t.h` 等；`scripts/apply-unused-includes.py` 显式跳过 thirdparty
- [x] **ZMQ / AMQP middleware 头注释**：`md_server_t`、`channel_t` 等 fanout/双端点角色与链路中文说明
- [x] **FTDC MD `OnRtnDepthMarketData` 判空**：`md_exchange_imp_t.h` 对 `pDepthMarketData==nullptr` 打 `PLOUTUS_LOGW` 并 return
- [x] **FTDC MD `RegisterFront` 生命周期**：增成员 `ip_` 保存前置地址，`RegisterFront(const_cast<char*>(ip_.c_str()))`（对齐 TD `ip_` 模式，避免构造参数悬空）
- [x] **`demo_ctp_live` connect 查询串行**：`demo_ctp_common.hpp` 先 `POSITION`，收到 `POS_STS` 后再发 `CUSTOMERCAPITAL`，缓解 CTP 查询流控 error -2（`PLOUTUS_CONNECT_QUERY_DELAY` 仅推迟首次查询，不能替代两笔间隔）
- [x] **`demo_xtp_md_dump`**：`xtp::md_exchange_t` → `tick_dumper_t` → FileSysDb，对等 `xtp.py`；`PLOUTUS_XTP_MD_*` 环境变量，无硬编码凭证
- [x] **`demo_rem_md_dump` / `demo_ustp_md_dump`**：对等 `rem.py` / `ustp.py`；`PLOUTUS_REM_MD_*` / `PLOUTUS_USTP_MD_*`；条件编译 `PLOUTUS_BUILD_REM` / `USTP`
- [x] **`demo_md_l2_dump`**：统一 L2/深度落盘，对等 `md_l2_template.py`；`PLOUTUS_MD_L2_VENDOR` 选择 remd/oes/sipui/oescap/ustpl2/gxl2p/dcel2/gxmd/dfitc_l2（按 CMake 编入的适配器）
- [x] **CTP TD `PosiDirection` 持仓方向**：`OnRspQryInvestorPosition` Short→`flag=-1`、Long/Net→`flag=1`、未知 `PLOUTUS_LOGW`（移除 Net `'1'` 的 `assert(false)`）；零持仓跳过；`bIsLast` 聚合在 `if(pInv)` 外
- [x] **CTP TD `OnRspQryInstrumentCommissionRate` `bIsLast` 聚合**：等到 `bIsLast` 再 `OnRtnQueryResult`；`pInstrumentCommissionRate` 判空后写费率并 `set_succeed(true)`；末包 `ErrorID!=0` 时 `set_succeed(false)` + `PLOUTUS_LOGW`
- [x] **CTP TD 查询 `ErrorID` 统一处理**：末包检查 `pRspInfo->ErrorID`；失败 `fail_query_rsp` 结束查询；`query_position_t` / `query_customercapital_t` 增 `succeed`；`trade_server` 区分查询失败 vs 真空仓
- [x] **查询 buffer 成员竞态**：CTP `exchange_imp_t` 按 `request_id` 独立 pending map（DEPTH/INSTR/COMMISS/POSITION/CUSTOMERCAPITAL/PLACEORDER）；SPI 末包 `take_pending` 后交付；`fail_query_send` 经 `clear_pending_query_context` 清理
- [x] **Python `query_result_failed()`**：[`prc.py`](src/python/scripts/prc.py) / [`callback.py`](src/python/scripts/callback.py) 在 POS_STS / CUSTOMERCAPITAL 回报前检查 `succeed=false`；[`query_dumper_t`](src/core/pricer/query_dumper_t.cpp) 跳过失败 append；示例注释对齐
- [x] **`td_exchange_imp_t` 默认分支 `assert(0)`**：[`td_exchange_imp_t.h`](src/core/exchange/ftdc/td_exchange_imp_t.h) 不可达/未知分支改 `PLOUTUS_LOGE`（`send`/`OnRtnQueryResult`/`do_get_td_id`/`do_td2proto_result`/`fail_query_send`）；`do_find_order_and_result` 修复 `rit->second`；移除 `assert.h`

---

## 短期可做

> 本节仅列 **仍开放** 项；上方「近期完成」含原短期清单中已落地条目。

- [ ] **仓库内明文 CTP/柜台凭证**：`src/examples/cpp/ctp_config.json` 含 SimNow 账号密码；Python 示例如 `test_ctp.py`、`query_position_real.py`、`get_contract_query_config.py`、`zmqsvr.py` 等硬编码密码 — 迁出为 `*.example` + 环境变量，`.gitignore` 忽略真实配置，清理已提交敏感值
- [ ] **Release 构建中 `assert(false)` 被静默跳过**：`-DNDEBUG` 下多处不可达分支（如 `src/middleware/zmq/md_server_t.h` L27、`channel_t.cpp`、`regression_t_initialization.cpp` 等）变为 no-op；不可达路径改 `logger_t::erro` + `std::terminate` 或专用 `PLOUTUS_UNREACHABLE` 宏（`td_exchange_imp_t` 已改 `PLOUTUS_LOGE`）
- [ ] **`regression_t` / bridge 深度用例**（可选）：基线 9+4 例已在 CI（`tests/strategy/`、`tests/bridge/`；含 `[regression][stop]`、`[regression][same_tick]`）；可再补 `NEXT_TICK_TOP` stop、多 conf fixture、录播样本、`spit()` 下单 payload
- [ ] **硬编码回放日期 / 合约**：CI（`.github/workflows/ci.yml` L66–67）、`generate_replay_sample.py` 等仍默认 `20161111` / `rb1705`（`run-cpp-demos.sh` 已支持 `PLOUTUS_TRADING_DAY` / `PLOUTUS_CONTRACT`；`demo_zmqmd` 默认当天）— CI 与 Python 脚本统一 env 并文档化
- [ ] **示例覆盖率约 40–45%**：L2/深度 C++ demo（`demo_md_l2_dump`）与 Python [`md_l2_template.py`](src/examples/python/md_l2_template.py) 已落地；按 [ADAPTERS.md](docs/ADAPTERS.md) 矩阵补其余缺失柜台最小示例
- [ ] **C++ demo 缺口（可选）**：见 [cpp/README.md §待补](src/examples/cpp/README.md#cpp-demo-gaps)（`demo_xtp_md_dump` / `demo_rem_md_dump` / `demo_ustp_md_dump` / `demo_md_l2_dump` 已落地）
- [ ] **ZMQ `md_server_t::send()` 为 `assert(false)`**：`src/middleware/zmq/md_server_t.h` L25–28 实现 `sender_i` 但不可调用；文档（[`ZMQ.md`](docs/ZMQ.md) §fanout）已说明 — 改为明确 `= delete` / 专用接口，避免 Release 静默 no-op

---

## 长期 / 按需

- [ ] **Python 3 迁移**：`scripts/run-ploutus.sh` 仍依赖 Python 2.7 + Protobuf 2.6.1；规划见 [`docs/PYTHON_MIGRATION.md`](docs/PYTHON_MIGRATION.md)（ctypes / pybind11 / 双栈，按团队排期）
- [ ] **CTP / 其他柜台 SDK 升级**：按 [`docs/ADAPTERS_UPGRADE.md`](docs/ADAPTERS_UPGRADE.md) bump `*VER` 与 `VENDOR_LIBS`
- [ ] **Trade Server `SUB_STR` / `ACK_STR`**：`msg_t.h` 已定义；`trade_server_t` 缺订阅/确认字符串通道收发 — 若业务需要，补全收发与 `tests/trade/` 用例
- [ ] **RPM 打包进 CI**：见 [`packaging/README.md`](packaging/README.md)（`-DPLOUTUS_BUILD_RPM=ON`）；可选无厂商 SDK 打包冒烟

---

## 备注

- **CentOS 7 高 GLIBCXX 适配器**：默认 OFF 已落地（见「近期完成」）；需 gxmd/gxl2p 等时 `-DPLOUTUS_BUILD_*=ON`
- **第三方依赖**：默认 **vendored** — `PLOUTUS_USE_THIRDPARTY=ON`、`PLOUTUS_USE_SYSTEM_LIBS=OFF`（`cmake/PloutusThirdparty.cmake`）；离线拉取 `bash thirdparty/fetch-vendor.sh`；EL7 系统 `librabbitmq-devel` 见 `cmake/rabbitmq-c-system-compat`
- **C++ demo**：`src/examples/cpp/` 共 **31** 个 `demo_*`；P0/P1 缺口已闭合、**全量可编**；**P2 待补**见 [cpp/README.md §待补](src/examples/cpp/README.md#cpp-demo-gaps)；`run-cpp-demos.sh` 默认 `core`（24 离线）/`backtest`（3 快烟）；`build-replay.sh` 默认 `-DPLOUTUS_BUILD_CPP_EXAMPLES=ON`
- **单测**：`ploutus_ut` 约 **47+** 用例（随 CTP/REM/ZMQ/AMQP 条件编入增减）；策略 `[regression]` **9** + bridge **4**；[`tests/README.md`](tests/README.md)
- **未编入 `ploutus_core` 的 `.cpp`**：仅 [`broker_t.cpp`](src/core/pricer/broker_t.cpp)（FIX 实验，默认不编入；见 [`src/core/README.md`](src/core/README.md) §未编入 ploutus_core）
- **示例覆盖率**：约 40–45%；L2/深度柜台有 [`md_l2_template.py`](src/examples/python/md_l2_template.py) + [ADAPTERS.md](docs/ADAPTERS.md)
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
PLOUTUS_CONFIG_DIR=src/examples/python ./build/ploutus/demo_list_signals_conf
PLOUTUS_TRADING_DAY=20161111 ./build/ploutus/demo_generate_replay_sample

# ── Python 示例（需先构建）────────────────────────────────────────────
bash scripts/run-ploutus.sh python2 src/examples/python/replay.py
bash scripts/run-ploutus.sh python2 src/examples/python/list_signals_conf.py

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
./ut "[regression]"              # 策略 9 + bridge 4（共 13）
./ut "[regression][stop]"        # stop()：MR 撤单 / BAR_INTERVAL 不撤
./ut "[regression][same_tick]"   # SAME_TICK_TAKER 同 tick / 下一 tick 不触发
./ut "[regression][risk]"        # Ts 零 max_size 拒单
./ut "[bridge]"                  # bridge::regression_t（4）
./ut "[trade_server]"            # trade_server_t（5）
./ut "[logger][core]"            # logger 单测
./ut "[fix][market_data]"        # FIX market_data 头
./ut "[adapter]"                 # CTP/REM 映射 smoke（需 SDK 已编入）
./ut "[adapter][ctp]"
./ut "[adapter][rem]"
```
