# trade 模块改进 backlog

结构化待办清单（中文）。开放项用 `- [ ]`，已落地项用 `- [x]`。链路专篇见 [`docs/TRADE_SERVER.md`](../../../docs/TRADE_SERVER.md)；单测见 [`tests/trade/`](../../../tests/trade/)。

---

## 确认的问题

### P0（逻辑缺陷，可导致错误下单/撤单或状态污染）

| # | 问题 | 位置 / 现象 |
|---|------|-------------|
| **P0-1** | **PLC_ORD 与 BAT_PLC_ORD 共用 `thread_local` id 映射状态** | `trade_server_t.cpp` L90–91：`thread_local uint64_t _id`、`thread_local std::deque<uint64_t> _pending_new_ids`。单笔 `PLC_ORD` 用 `_id` 记「待映射策略 id」；批量 `BAT_PLC_ORD` 在 L175 `clear()` 队列并用队列消费 NEW。并发或交错调用时，单笔 NEW 可能错绑到批量 id，或批量队列被单笔覆盖。 |
| **P0-2** | **`pre_place_order` 失败时装饰器链无统一回滚** | `order_handler_i::place_order`：`pre` 失败直接 `return false`，**不**调用 `post_place_order`。外层已执行的 `pre`（如 `order_manage_t` 建 `id2state_`、`position_manage_t` 加在途量、`self_trade_checker_t` GFD `add`）不会自动撤销。拒单路径仅 `trade_server_t` 侧 `del_result` + 策略 `ORD_STS`，内部账本残留。 |
| **P0-3** | **`ABT_ORD` 撤单 `rget_id` 未映射时静默返回 0** | `trade_server_t::rget_id` L342–346：`ridmap_[to_id]` 无条目时 `std::map` 默认构造 **0**。策略 id 无效或映射已清理时，撤单以 `local_id=0` 转发 Td，无日志、无策略拒单。 |
| **P0-4** | **`self_trader_t` 对 `ABT_ORD` 为空实现** | `self_trader_t.cpp` L58–61：`ABT_ORD` 分支体为空。压测/模拟路径发撤单时消息被吞掉，既不转发 Ts 也不回报策略。 |
| **P0-5** | **`init_query` 持仓与 conf 初始化双重累加** | 构造链：`position_manage_t` 构造时 `reload_position()` 已从 `risk.conf` 灌入昨/今仓；`init_query` → `POS_STS` → `on_position` 对同字段 **`+=`**（L541–559），未先清零。实盘查询持仓会叠在 conf 基数上，风控 max_size / 开平方向可能偏差。 |
| **P0-6** | **`strategy_manager_t::post_on_result` 对 null receptor 无防护** | L68/74：`get(result.local_id())->recv(...)` 无空指针检查。`strategies_` 已 `del`、或未 `add`、或 `shared_ptr` 失效时可能 **SIGSEGV**。 |

### 边界 / 可疑项（P1，行为需文档化或按场景加固）

| # | 问题 | 说明 |
|---|------|------|
| **P1-1** | **`init_query` 固定 `sleep(1s)` vs 回报驱动串行** | L120：`sleep_for(seconds(1))` 后发资金查询。CTP 流控更稳妥是 POSITION **回报后**再 CUSTOMERCAPITAL（见 `demo_ctp_common.hpp`）；固定 sleep 在慢回报/失败时仍可能 -2，在快回报时浪费 1s。 |
| **P1-2** | **`query_pos_` / `query_cap_` 一次性槽位** | `atomic<bool>` 仅首次 `POS_STS`/`CUSCAP_STS` 有效（含 `succeed=false` 失败回报）。`reload_position()` 重查、二次 `init_query`、查询失败后重试均无法再次灌账；失败回报也占槽位。 |
| **P1-3** | **`on_capital` 叠加而非覆盖** | `remain_margin += availablecapital`（L573）。`reload_config()` 已设 `total_margin` 基数，查询资金再 **加** 可用资金，语义是「配置保证金 + 柜台可用」；若 conf 已含全额则重复计入。 |
| **P1-4** | **IOC 仅 `check`、GFD 才 `add` 进自成交簿** | `self_trade_checker_t`：IOC 通过检查但不占位，连续 IOC 同价对敲无法互斥；GFD 占位至 `done`。属规则选择，但需与业务预期一致。 |
| **P1-5** | **`order_manage_t::pre_on_result` 均价除零风险** | L68：`(…)/ result.filled_volume()`，当回报 `filled_volume==0` 且带 `price/volume` 时除零或未定义。 |
| **P1-6** | **`thread_local` 与 Ts 多线程假设** | 若未来多线程并发 `send`/`recv` 同一 `trade_server_t`，`thread_local` id 状态与 `recursive_mutex` 保护的 map 不一致；当前单线程 receptor 模型下风险主要在 P0-1 的 **消息类型交错** 而非真多线程。 |
| **P1-7** | **`register_strategy` 名表与按单 `receptor` 双轨** | `strat_name2strat_` 登记名→receptor，但 `PLC_ORD` 实际用 `send(..., receptor)` 参数；名表仅 `get_strategy` 查询，易误解为按名路由。 |
| **P1-8** | **拒单后 `sm_->add` 已执行** | `trade_server_t` 在 `place_order` **之前** `sm_->add(_id, receptor)`；拒单时 `post_place_order` 会 `del`，但若 P0-6 时序错乱仍危险。 |

### 设计取舍（刻意行为，非缺陷）

| 项 | 说明 |
|----|------|
| **`ORD_STS` `NEW` 不上报策略** | Ts `recv` L232–242：仅 `map_id`，策略只见 ACCEPT 及之后（见 TRADE_SERVER.md）。 |
| **`strategy_manager` IOC 回报过滤** | `post_on_result`：IOC 仅在 `done` 或 `ACCEPT` 时 `recv`；中间 PARTIAL 不上报，减策略回调流量。 |
| **`SUB_STR` / `ACK_STR` 未实现** | `msg_t.h` 已定义；`trade_server_t` 无字符串通道（根 `TODO.md` 长期项）。 |
| **`EXT_ABT` 不做 id 映射** | 按 `exchange_id` 外部撤单直转 Td。 |
| **`self_trader_t` 本地模拟成交** | 订阅 `PUB_MKT` 后本地撮合，真实单经 `ts_->send(PLC_ORD)`；与 Ts 风控链并行一套 `strategy_manager`（空 decoratee）。 |

---

## 改进方案

> 每项含：**问题简述**、**推荐改法**、**改动范围**、**测试建议**。实施顺序见下节。

### P0-1 — PLC_ORD / BAT_PLC_ORD 并发 id 映射

- **问题简述**：`thread_local _id` 与 `_pending_new_ids` 在单笔与批量、以及交错 NEW 回报间共享，映射错乱。
- **推荐改法**：
  1. 将「待绑定策略 id」迁入 `trade_server_t` 成员（如 `pending_new_id_` 单笔 + `std::deque<uint64_t> pending_batch_ids_` 批量），由 `mutex_` 保护；
  2. 或按 `msg` 类型分支使用独立成员，**禁止**跨类型 `clear()`；
  3. `recv(ORD_STS NEW)` 明确区分来源：有 batch 队列则 pop_front，否则用单笔 pending。
- **改动范围**：`trade_server_t.cpp`（L90–91、L150–151、L171–215、L232–239）；可选 `trade_server_t.h` 增成员。
- **测试建议**：`[trade_server]` 增例：BAT 两笔 NEW 顺序映射；BAT 进行中插单笔 PLC_ORD；NEW 乱序时拒识未知 td_id。

### P0-2 — pre_place_order 失败无装饰器回滚

- **问题简述**：内层 `pre` 成功后外层 `pre` 失败，已写入的 order_manage 状态、position 在途量、GFD 自成交簿不恢复。
- **推荐改法**（二选一或组合）：
  1. **失败路径显式回滚**：`order_handler_i::place_order` 在 `pre` 失败时逆序调用各层 `post_place_order(..., false)`（需保存已执行层栈）；
  2. **各层补强**：`order_manage_t::post_place_order(false)` **erase** `id2state_`；`position_manage_t::post_place_order(false)` 已有 `add_processing_volume(..., true)`，确认拒单路径 `direction` 已写入；`self_trade_checker_t` 已对 GFD `remove`，确认 IOC 无需回滚。
- **改动范围**：`order_handler_i.cpp`、`order_manage_t.cpp`；必要时 `position_manage_t.cpp`、`self_trade_checker_t.cpp`。
- **测试建议**：新增 `tests/trade/order_handler_chain_test.cpp`：GFD 自成交拒单后同价可再下；超 max_size 拒单后 `id2state_` 空；在途量恢复。

### P0-3 — ABT_ORD rget_id 未映射静默 0

- **问题简述**：无效策略 local_id 撤单变为向 Td 发 `local_id=0`。
- **推荐改法**：`rget_id` 或 `send(ABT_ORD)` 分支：查不到映射时 `PLOUTUS_LOGW` + 向策略 `recv` 拒单 `ORD_STS`（`REJECT` + reason），**不**转发 Td。
- **改动范围**：`trade_server_t.cpp` L133–142、L342–346。
- **测试建议**：`[trade_server]`：未下单直接撤单；订单 `done` 后撤单；映射存在时仍通过（现有用例保持）。

### P0-4 — self_trader ABT_ORD 空分支

- **问题简述**：模拟策略撤单无操作。
- **推荐改法**：
  1. 本地 waiting 队列按 `local_id` 取消并回报 `CANCEL`/`REJECT`；
  2. 对已转发 Ts 的单，构造 `cancel_order_t` 调 `ts_->send(ABT_ORD, …)`（需 `lid2rid_` 映射）；
  3. 若暂不支持，至少 `PLOUTUS_LOGW` + 策略侧 `REJECT`，避免静默丢消息。
- **改动范围**：`self_trader_t.cpp` L56–61；可选 `self_trader_t.h`。
- **测试建议**：`tests/trade/self_trader_test.cpp`（新建）：waiting 撤单；已 place 到 Ts 的撤单转发。

### P0-5 — init_query 持仓双重累加

- **问题简述**：conf 初始化 + 查询回报叠加同一 `position_t` 字段。
- **推荐改法**（择一）：
  1. `on_position` 首次应用前 `positions_.clear()` 或按合约 **赋值** 而非 `+=`；
  2. 区分来源：`reload_position()` 仅 conf；`on_position` 仅柜台，构造时不调 `reload_position()` 持仓段；
  3. 文档强制二选一：实盘只用查询 **或** 只用 conf，并在 `reload_position` / `init_query` 注释中写明互斥。
- **改动范围**：`position_manage_t.cpp` `on_position`、`reload_position`；`trade_server_t::init_query` 注释；`docs/TRADE_SERVER.md`。
- **测试建议**：`[trade_server]` 或 `[position_manage]`：conf 有昨仓 + POS_STS 同合约，断言不 double。

### P0-6 — post_on_result null receptor

- **问题简述**：`get(id)` 可能为空仍 `->recv`。
- **推荐改法**：`auto r = get(...); if (!r) { PLOUTUS_LOGW; return; }`；`get` 改返回 `shared_ptr` 并文档化线程安全。
- **改动范围**：`strategy_manager_t.cpp` L61–82；可选 `strategy_manager_t.h`。
- **测试建议**：手工模拟 `del` 后迟到的 `ORD_STS`；或注入空 `shared_ptr`。

### P1-1 — init_query sleep vs 回报驱动

- **问题简述**：固定 1s 与 CTP 流控最佳实践不一致。
- **推荐改法**：`init_query` 仅发 POSITION；在 `recv(POS_STS)` 成功后再发 CUSTOMERCAPITAL（与 `demo_ctp_common.hpp` 对齐）。保留 env 可配置延迟作兜底。
- **改动范围**：`trade_server_t.cpp` `init_query`、`recv`；`docs/TRADE_SERVER.md`。
- **测试建议**：fake td 顺序回报，断言第二笔查询在 POS 之后。

### P1-2 — query_pos_ / query_cap_ 一次性

- **问题简述**：重查与失败占槽无法再次灌账。
- **推荐改法**：`reload_position()` 重置 `query_pos_`/`query_cap_`；或改为计数/世代号；`succeed=false` **不占** 有效槽（允许重试）。
- **改动范围**：`trade_server_t.cpp`、`trade_server_t.h`；`reload_position` 公开 API。
- **测试建议**：扩展 duplicate 用例：失败 POS 后重试成功可 `on_position`。

### P1-3 — on_capital 叠加语义

- **问题简述**：`remain_margin` 累加可用资金，与 conf 基数关系模糊。
- **推荐改法**：文档明确公式；或改为 `remain_margin = total_margin` 基准再 `=` 可用资金；`reload_config` 与 `on_capital` 互斥策略写清。
- **改动范围**：`position_manage_t.cpp` `on_capital`、`reload_config`；`docs/TRADE_SERVER.md`。
- **测试建议**：仅 conf、仅查询、两者皆有三种 fixture 断言 margin。

### P1-4 — IOC 自成交仅 check

- **问题简述**：连续 IOC 同价不互斥。
- **推荐改法**：若业务需要，IOC 也短时占位（至 ACCEPT/done）；否则在 TRADE_SERVER / risk 文档标明「仅 GFD 防自成交」。
- **改动范围**：`self_trade_checker_t.cpp` 或文档。
- **测试建议**：连续两笔 IOC 同价交叉，第二笔拒/过取决于产品决策。

### P1-5 — order_manage 均价除零

- **问题简述**：`filled_volume==0` 时除法不安全。
- **推荐改法**：`if (result.filled_volume() > 0 && result.has_price() && result.has_volume())` 再更新均价；或与 `position_manage_t::pre_on_result` 一致用增量公式。
- **改动范围**：`order_manage_t.cpp` L66–69。
- **测试建议**：`[order_manage]` 回报 filled_volume=0 带 price/volume 不崩溃。

### P1-6 — thread_local 与多线程

- **问题简述**：成员化 id 状态后仍须明确 Ts 单线程契约。
- **推荐改法**：P0-1 成员化后，在 `trade_server_t.h` 注释「非线程安全，单 receptor 线程调用」；若需多线程，全状态纳入 `mutex_`。
- **改动范围**：文档 + P0-1 改动。
- **测试建议**：文档/注释审查为主；可选 TSAN 单线程回归。

### P1-7 — register_strategy 名表

- **问题简述**：名表与 per-send `receptor` 并存，API 易混。
- **推荐改法**：文档说明 `register_strategy` 供查询/多策略注册，**ORD 路由以 `send` 的 receptor 为准**；或废弃名表统一入口。
- **改动范围**：`trade_server_t.cpp` 注释、`docs/TRADE_SERVER.md`。
- **测试建议**：文档测试；可选 register 后 send 用不同 receptor 断言路由到后者。

### P1-8 — 拒单前 sm_->add

- **问题简述**：add 在 place_order 前，依赖 post 失败 del。
- **推荐改法**：将 `sm_->add` 移入 `strategy_manager_t::pre_place_order`（place 成功后再登记），或 place 成功后再 add；与 P0-6 一并加固。
- **改动范围**：`trade_server_t.cpp`、`strategy_manager_t.cpp`。
- **测试建议**：拒单后 `get(id)` 为空；正常单仍可路由 ORD_STS。

---

## 推荐实施顺序

```
P0-3 / P0-4  →  P0-1  →  P0-2  →  P1-5 / P1-7 / P1-8  →  P1-6
     ↓              ↓
  P0-5 / P0-6（可与 P0-2 同批）
```

| 阶段 | 项 | 理由 |
|------|-----|------|
| 1 | **P0-3、P0-4** | 撤单与模拟路径改动面小、风险直观，先堵错误 id 与静默丢消息 |
| 2 | **P0-1** | id 映射为核心契约，单测已覆盖 happy path，需先修 bat/单笔共用 |
| 3 | **P0-2** | 装饰器回滚涉及链式协议，依赖 P0-1 后映射稳定 |
| 4 | **P0-5、P0-6** | 持仓双计与空指针可随 P0-2 测试一并验证 |
| 5 | **P1-5、P1-7、P1-8** | 均价、API 语义、add 时序 — 局部加固 |
| 6 | **P1-6** | 多线程契约在 id 成员化后收尾；P1-1–P4 按柜台/业务排期 |

---

## 刻意不改（除非产品变更）

- **`ORD_STS NEW` 不回调策略** — 与 Td/策略约定一致，减少回调噪声。
- **`strategy_manager` IOC 中间态过滤** — 策略层已按 ACCEPT/done 处理；改则增加 PARTIAL 流量。
- **`SUB_STR` / `ACK_STR`** — 无当前业务需求前不扩 Ts 协议（见根 `TODO.md`）。
- **`EXT_ABT` 不映射 local_id** — 外部撤单语义独立。
- **装饰器链顺序** `position → order → self_trade → strategy` — 风控优先级已固化，不重排。
- **`self_trader_t` 本地撮合模型** — 压测专用，不替代 Ts 风控；仅补全 ABT（P0-4）。

---

## 测试覆盖缺口

当前 [`tests/trade/trade_server_test.cpp`](../../../tests/trade/trade_server_test.cpp)（`[trade_server]` **5** 例）覆盖：

- [x] 单笔下单 id 映射、ACCEPT/FILLED 回报
- [x] 撤单 remapping（**未覆盖**无效 id）
- [x] 风控拒单（EXCEED_MAX_POS）
- [x] QUE_ORD 转发
- [x] POS/CUSCAP 重复忽略

**缺失**（建议新增文件或标签）：

| 区域 | 建议用例 |
|------|----------|
| **BAT_PLC_ORD** | 批量映射、部分拒单、accepted 压缩列表 |
| **装饰器链** | `self_trade_checker` / `order_manage` / `position_manage` 独立或串联 |
| **P0-2 回滚** | 拒单后账本/在途量/自成交簿清空 |
| **P0-5 持仓** | conf + POS_STS 不 double |
| **P1-2 查询** | 失败不占槽、reload 后可重查 |
| **P1-5 均价** | filled_volume=0 |
| **self_trader** | 本地撮合、**ABT_ORD**（P0-4） |
| **strategy_manager** | IOC 过滤、GFD 全状态、null receptor（P0-6） |

运行：`./ut "[trade_server]"`（见根 [`TODO.md`](../../../TODO.md) §参考命令）。

---

## 相关文档

- [`docs/TRADE_SERVER.md`](../../../docs/TRADE_SERVER.md) — Ts 消息表、id 映射、init_query
- [`docs/SENDER_RECEPTOR.md`](../../../docs/SENDER_RECEPTOR.md) — sender/receptor 模型
- [`docs/TRADE_SERVER.md` §启动查询](../../../docs/TRADE_SERVER.md#启动查询-init_query) — CTP 流控与 `succeed`
- 根清单：[`TODO.md`](../../../TODO.md) §trade 模块
