# 厂商柜台 SDK（.so / 头文件）获取与放置

本文说明 ploutus 各**适配器**所需的厂商动态库与头文件如何获取、应放在仓库中的什么路径，以及 CMake / 运行时的行为。内容与各 `src/adapters/*/CMakeLists.txt` 中的 `*VER` 变量及 `VENDOR_LIBS` 列表一致。

---

## 通用规则

1. **来源**：柜台 / 行情 SDK 由**期货公司、券商或厂商**提供（安装包、FTP、开户材料附带等），**通常不在公开 Git 仓库中**，也无法通过 `fetch-vendor.sh` 下载。须自行取得并解压到本仓库对应目录。
2. **目录结构**（每个适配器只保留**当前 CMake 使用的一个版本目录**）：

   ```text
   src/adapters/<adapter>/<version>/
   ├── include/     # 厂商头文件（.h）
   └── lib/         # 厂商 .so（文件名须与下表一致）
   ```

3. **完整性**：`ploutus_adapter_module()` 会检查 `VENDOR_LIBS` 中**每一个**路径；**任一** `.so` 不存在则**整个适配器被跳过**（不生成静态库、不注册拷贝），配置阶段输出类似：

   ```text
   Skipping ctp adapter: vendor SDK missing under .../src/adapters/ctp
   ```

   实现见 `cmake/PloutusAdapter.cmake`。

4. **升级 SDK 版本**：修改对应 `CMakeLists.txt` 中的 `*VER`（及 `VENDOR_LIBS` 文件名若厂商变更），将新 SDK 放入新版本目录；旧版本目录可删除以免混淆。详细步骤见 **[ADAPTERS_UPGRADE.md](ADAPTERS_UPGRADE.md)**。

5. **勿随意提交**：是否将厂商 `.so` 提交 Git 由团队合规策略决定；对外开源或 CI 场景通常**不提交**，仅在本机 / 内网放置。

---

## 构建与运行时行为

| 阶段 | 行为 |
|------|------|
| **配置 / 链接** | SDK 齐备的适配器会编译为 `lib<name>.a`，输出到仓库根 `libs/`；`libc_mod.so` 链接各适配器静态库及厂商库搜索路径。 |
| **CTP 特殊处理** | `thostmduserapi_se.so` / `thosttraderapi_se.so` 无 `lib` 前缀时，CMake 会在同目录创建 `libthost*.so` 符号链接供链接器使用（`ploutus_resolve_vendor_link_path`）。 |
| **构建后拷贝** | 已注册的全部厂商 `.so` 由目标 `ploutus_vendor_libs` **复制**到 `build/ploutus/`（与 `libc_mod.so` 同目录）；无 `lib` 前缀的 CTP `.so` 会额外创建 `lib*.so` 符号链接供运行时加载。 |
| **运行时 rpath** | `libc_mod.so` 带 `-Wl,-rpath,$ORIGIN`，优先从**同目录**（`build/ploutus/`）加载厂商 `.so`；**不**嵌入 `src/adapters/...` 源码路径。 |
| **Python 示例** | 推荐 `bash scripts/run-ploutus.sh` 或设置 `LD_LIBRARY_PATH` 指向 `build/ploutus/`（见 `src/examples/README.md`）。 |
| **libpcap 运行时** | **gxl2p**、**oescap** 等厂商 `.so` 可能依赖 `libpcap.so.0.8`（旧 soname）。`bootstrap-centos7.sh` / `build-centos7.sh` 会调用 **`scripts/fix-libpcap-soname.sh`**（系统 `/lib64` + `build/ploutus/` 本地 symlink）；亦可 `bash scripts/check-libpcap.sh --fix` 检查并修复。 |
| **SDK 缺失时** | 该适配器不参与链接；`mkt.cpp` 等工厂对对应 `type` 返回 `nullptr` 并写日志。详见下文 **[查询（query_t）](#查询query_t与持仓--资金)** 与 Python `_require_handle` 差异。 |

---

## 关闭某个适配器（无 SDK 时）

根 `CMakeLists.txt` 提供 `PLOUTUS_BUILD_<NAME>` 选项（默认 ON）。无 SDK 时可显式关闭，避免反复看到 skip 提示：

```bash
cmake .. -DPLOUTUS_BUILD_XTP=OFF -DPLOUTUS_BUILD_CTP=OFF
# 或在 scripts/build-centos7.sh 生成的 build 目录中追加上述 -D
```

也可组合多个 `-DPLOUTUS_BUILD_*=OFF`。完整选项表见根目录 [README.md](../README.md) 中「CMake 选项」一节。

---

## 各适配器：版本目录与必需 `.so`

下表按 `src/adapters/<dir>/CMakeLists.txt` 汇总。**市场**列（期货 / 证券 / 期货+证券 / L2 专用）详见 [ADAPTERS.md § 市场分类](ADAPTERS.md#市场分类期货--证券)。**所有列出的 `.so` 均须存在**，适配器才会参与构建。

| 目录 | 市场 | CMake 选项 | 版本变量 / 目录名 | 必需 `lib/*.so` | 说明（概要） |
|------|------|------------|-------------------|-----------------|--------------|
| `ctp/` | 期货 | `PLOUTUS_BUILD_CTP` | `CTPVER` → `v6.3.15` | `thostmduserapi_se.so`<br>`thosttraderapi_se.so`<br>`LinuxDataCollect.so` | 上期 CTP 期货；行情 + 交易 + 采集库 |
| `ustp/` | 期货 | `PLOUTUS_BUILD_USTP` | `USTPVER` → `v2.00-P01` | `libUSTPmduserapi.so`<br>`libUSTPtraderapi.so` | USTP 期货 |
| `ustpl2/` | 期货 · L2 专用 | `PLOUTUS_BUILD_USTPL2` | `USTPL2VER` → `v0.1` | `libustpl2_api.so` | USTP L2，仅 Md |
| `xtp/` | 证券 | `PLOUTUS_BUILD_XTP` | `XTPVER` → `v1.1.12.7` | `libxtpquoteapiD.so`<br>`libxtptraderapiD.so` | 中泰 XTP 证券（Debug 后缀 `D` 以 CMake 为准） |
| `rem/` | 期货+证券 | `PLOUTUS_BUILD_REM` | `REMVER` → `v2.0.3.51` | `libEESQuoteApi.so`<br>`libEESTraderApi.so` | 盛立 REM；Md `location=""` 期货 / `"sh"` 股票 |
| `remd/` | 证券 · L2 专用 | `PLOUTUS_BUILD_REMD` | `REMDVER` → `v1.0` | `libremd_api.so` | REM 证券 L2 深度，仅 Md |
| `oes/` | 证券 · L2 专用 | `PLOUTUS_BUILD_OES` | `MDSVER` → `v0.15.5.4-20180222` | `liboes_api.so` | 宽睿 OES / MDS 证券 L2 |
| `oescap/` | 证券 · L2 专用 | `PLOUTUS_BUILD_OESCAP` | `OESVER` → `v0.1` | `liboescap_api.so` | OES CAP 证券 L2 |
| `sipui/` | 证券 · L2 专用 | `PLOUTUS_BUILD_SIPUI` | `SIPUIVER` → `sipui_20190118` | `libsipui2x64.so` | SIPUI 沪深 L2 |
| `dfitc/` | 期货 | `PLOUTUS_BUILD_DFITC` | `DFITCVER` → `v1.4.1.5`<br>`X1FITCVER` → `x1v1.5.0.11`<br>`L2FITCVER` → `l2v1.1.5.1` | `v1.4.1.5/lib/libDFITCMdApi_EN.so`<br>`v1.4.1.5/lib/libDFITCTraderApi_EN.so`<br>`x1v1.5.0.11/lib/libx1_dfitc_api.so`<br>`l2v1.1.5.1/lib/liblevel2Api.so` | 飞马 DFITC 期货；**三个**版本子目录 |
| `gxmd/` | 期货 · L2 专用 | `PLOUTUS_BUILD_GXMD` | `GXMDVER` → `v0.1` | `libgxmd_api.so` | 国信期货行情，仅 Md |
| `gxl2p/` | 期货 · L2 专用 | `PLOUTUS_BUILD_GXL2P` | `GXL2VER` → `v0.1` | `libcffexl2_api.so` | 中金所 L2，仅 Md |
| `dcel2/` | 期货 · L2 专用 | `PLOUTUS_BUILD_DCEL2` | `DCEL2VER` → `v0.1` | `libdcel2_api.so` | 大商所 L2，仅 Md |

**合计：13 个**带 `ploutus_adapter_module` 的适配器目录（与上表一致）。

### 路径示例（CTP）

```text
src/adapters/ctp/v6.3.15/
├── include/
│   ├── ThostFtdcMdApi.h
│   ├── ThostFtdcTraderApi.h
│   └── ...
└── lib/
    ├── thostmduserapi_se.so
    ├── thosttraderapi_se.so
    └── LinuxDataCollect.so
```

### 路径示例（DFITC，多版本目录）

```text
src/adapters/dfitc/
├── v1.4.1.5/include/   v1.4.1.5/lib/libDFITCMdApi_EN.so ...
├── x1v1.5.0.11/include/   x1v1.5.0.11/lib/libx1_dfitc_api.so
└── l2v1.1.5.1/include/    l2v1.1.5.1/lib/liblevel2Api.so
```

---

## 如何获取 SDK（按厂商类型）

以下为常见渠道，**以你方期货公司 / 券商合同与最新文档为准**；文件名须与上表一致（厂商升级后可能更名，需同步改 `CMakeLists.txt`）。

| 类型 | 常见获取方式 |
|------|----------------|
| **CTP** | 通过期货公司申请 CTP 实盘 / 仿真权限后，从上期技术或期货公司提供的 **API 开发包**（Linux x64）解压；注意 API 版本与 `CTPVER` 一致。 |
| **XTP** | 中泰证券 XTP 开放平台或客户经理提供的 SDK 包。 |
| **REM / REMD** | 盛立科技（Shengli）向机构客户发布的 API 包。 |
| **OES / OESCAP** | 宽睿（Quant360 等）证券 / 行情 API 包。 |
| **USTP / USTPL2** | 期货公司与 USTP 厂商提供的 Linux SDK。 |
| **DFITC** | 飞马等柜台厂商包；本仓库需 **主柜台 + X1 + L2** 三套目录同时齐备。 |
| **GXMD / GXL2P / DCEL2 / SIPUI** | 对应券商或交易所合作厂商提供的专用行情 / L2 SDK。 |

若厂商包内 `.so` 带版本后缀或与表内名称不同，可在 `lib/` 下建立**同名符号链接**，或修改 `VENDOR_LIBS` 后重新配置 CMake。

---

## 查询（`query_t`）与持仓 / 资金

本节说明 **`query_order_t` 查询**在各 TD 柜台上的支持差异、Python/C++ 调用方式，以及 **`new_md` / `new_td` 返回 `nullptr`** 时的行为。权威 proto 定义：[`src/core/protobuf/query_t.proto`](../src/core/protobuf/query_t.proto)；消息类型注释：[`src/core/protobuf/msg_t.h`](../src/core/protobuf/msg_t.h)（注明 **QUERY 并非所有 TD 通用**）。

### 消息模型

| 方向 | `msg_t` 类型 | protobuf 载荷 |
|------|--------------|---------------|
| 请求 | `QUE_ORD` | `query_order_t`（`contract` + `kind`） |
| 响应 | `DEPTH_STS` | `query_depth_result` |
| 响应 | `INSTR_STS` | `query_instrument_result` |
| 响应 | `COMIS_STS` | `query_commission_result` |
| 响应 | `POS_STS` | `query_position_t` |
| 响应 | `PLCORD_STS` | `query_placeorder_t` |
| 响应 | `CUSCAP_STS` | `query_customercapital_t` |

`query_order_t.kind` 枚举（与 proto 一致）：

| `kind` | 含义 |
|--------|------|
| `DEPTH` (0) | 深度 / 快照类行情查询（经 **TD** 发起，非 Md 订阅） |
| `INSTR` (1) | 合约 / 品种信息 |
| `COMMISS` (2) | 手续费率 |
| `POSITION` (3) | 持仓 |
| `PLACEORDER` (4) | 在途报单 |
| `CUSTOMERCAPITAL` (5) | 资金 / 账户权益 |

### 调用链（概要）

```
Python prc.QueryDumper.query_*()
    → td.send(QUE_ORD, query_order_t)
    → td_exchange_imp_t::send（ftdc 模板）
    → 各适配器 do_query_action_with_id → 厂商 ReqQry*
    → 回调组装 query_*_t → receptor.recv(DEPTH_STS / POS_STS / …)

mkt.Ts(real Td) 构造时
    → trade_server_init_query() / trade_server_t::init_query()
    → QUE_ORD kind=POSITION（无 sleep）
    → POS_STS 到达后（成功或失败）链式发 QUE_ORD kind=CUSTOMERCAPITAL
    → query_pos_ / query_cap_ 成功占槽后忽略重复回报；succeed=false 不占槽可重试
    → risk.conf 已灌仓/资金时 on_position / on_capital 跳过覆盖（见 TRADE_SERVER.md）
```

C++ 落盘示例：[`query_dumper_t`](../src/core/pricer/query_dumper_t.cpp)（当前 `recv` 处理 `DEPTH_STS` / `INSTR_STS` / `COMIS_STS` / `POS_STS`，**不含** `CUSCAP_STS` / `PLCORD_STS`）。

### 各 TD 适配器：`query_order_t.kind` 支持矩阵

实现位置：各 `src/adapters/*/td_exchange_t.cpp` 中的 `do_query_action` / `do_query_action_with_id`。未重写则继承 ftdc 模板默认 `do_query_action_with_id`（返回 **-1**）→ `fail_query_send` → 对应 `*_STS`（`succeed=false`），**不是**静默无响应。

| TD 适配器 | Python `mkt.Td.*` | `POSITION` | `CUSTOMERCAPITAL` | `COMMISS` | `DEPTH` | `INSTR` | `PLACEORDER` | 备注 |
|-----------|-------------------|------------|-------------------|-----------|---------|---------|--------------|------|
| **CTP** | `CTP` (0) | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | 最全；查询 `bIsLast` 时 `take_pending` 一次；登录后 `ReqSettlementInfoConfirm` + `MaxOrderRef` 种子；撤单靠 `OrderSysID` + `id_jys`（ExchangeID） |
| **USTP** | `USTP` (1) | ✅（可按 `contract` 过滤） | ❌ | ❌ | ❌ | ❌ | ❌ | 仅 `POSITION` |
| **DFITC X1** | `X1TD` (2) | ✅ | ✅ | ❌ | ❌ | ✅ | ✅ | Comm/Depth 无 X1 API；Comm 见 REM/CTP |
| **REM** | `REM` (3) | ✅ | ✅ | ✅ | ❌ | ✅ | ✅ | `DEPTH` 不支持（用 `Md.REM`）；未实现 kind 返回 -1 并打 WARN |
| **XTP** | `XTP` (4) | ✅ | ✅ | ❌ | ❌ | ❌ | ✅ | Comm/Instr/Depth 无 Td API（Instr 用 `Md.XTP` QueryAllTickers；Depth 用 Md 订阅） |
| **TdRander** | 仿真 | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | 仅下单/成交，无查询 |

**仅 Md、无 TD 的适配器**（OES、SIPUI、REMD、GXMD 等）：不参与 `QUE_ORD`；持仓/资金需连对应 **Td** 或使用 CTP/REM/USTP。

### Python 工厂 `nullptr` 行为

工厂实现在 [`src/python/mkt.cpp`](../src/python/mkt.cpp)：

| 工厂 | 返回 `nullptr` 的情况 | 日志 |
|------|------------------------|------|
| `new_md(type)` | SDK 未编入、`PLOUTUS_BUILD_*=OFF`、未知 type | `fail_md(...)` → erro 日志 + `nullptr` |
| `new_td(type)` | SDK 未编入、`PLOUTUS_BUILD_*=OFF`、未知 type | `fail_td(...)` → erro 日志 + `nullptr` |
| `new_amq_svr` / `new_zmq_svr` | 传入 `md == nullptr` | 单独 erro 日志 |

Python 侧（[`mkt.py`](../src/python/scripts/mkt.py)）：

- **`Md`**：构造后调用 `_require_handle`，`NULL` 时立刻 `RuntimeError`（提示查日志、SDK 路径）。
- **`Td`**：**未**调用 `_require_handle`；`NULL` 句柄可能延迟到 `Ts` / `QueryDumper` / 首次 `send` 才暴露问题。**务必先看构建日志或 `libc_mod` 加载时的 erro 行。**
- **`Ts(TdRander)`**：跳过 `init_query`（仿真无持仓查询）。
- **`Ts(真实 Td)`**：自动 `init_query()`：先查持仓，`POS_STS` 后再链式查资金（无固定 sleep）。

SDK 缺失时 CMake **跳过整适配器**，对应 `type` 在 `switch` 中走 `default` → `nullptr`，**不是**运行时连柜台失败。

### 示例脚本（需可用 TD + 账号）

| 脚本 | 作用 |
|------|------|
| [`query_contract.py`](../src/examples/python/query_contract.py) | 按 `instrs.txt` 批量查 **COMMISS**，落盘 `output_contract` |
| [`query_position_real.py`](../src/examples/python/query_position_real.py) | 查 **POSITION**（`QueryDumper.query_position()`） |
| [`get_position_config.py`](../src/examples/python/get_position_config.py) | 单合约 COMMISS + 全量 POSITION |

最小用法（**CTP 已构建且 SDK 在树内**）：

```python
import ploutus_env
ploutus_env.setup()
from ploutus import mkt, prc, db, log

log.reset("", log.VERBOSE)
td = mkt.Td(ip="tcp://...", broker="...", user="...", password="...", type=mkt.Td.CTP)
# 若 td 为 NULL，此处不报错；QueryDumper/send 可能 segfault — 应先确认 build 无 Skipping ctp

fs = db.FileSysDb("query_out")
qd = prc.QueryDumper(td, fs, "commission")
qd.query_comission("rb1705")   # kind=COMMISS，需 CTP/REM
# qd.query_position()          # kind=POSITION
```

运行：`bash scripts/run-ploutus.sh python2 src/examples/python/query_contract.py`（勿提交真实口令）。

### 常见问题

| 现象 | 原因 | 处理 |
|------|------|------|
| `Md/Td adapter not built or unknown type` | 未编适配器或 type 错误（含旧版 22–30 等已废弃整数） | `-DPLOUTUS_BUILD_CTP=ON` + SDK 齐备；核对 [ADAPTERS.md § type 速查](ADAPTERS.md#python-工厂-type-速查) 中的 `mkt.Md.*` / `mkt.Td.*` 常量 |
| 查询无响应 / 进程 abort | USTP 仅 Pos；TdRander 无 query；REM/XTP 上用了不支持的 kind（如 REM `DEPTH`、XTP `COMMISS`） | 对照上表；CTP 上先试 `POSITION` / `COMMISS` |
| `Ts` 启动后持仓仍为 0 | 查询失败（`succeed=false` 不占槽）；或 conf 未灌仓且柜台回报空；成功后重复 `POS_STS` 被忽略 | 看 TD 日志；手动 `QueryDumper.query_position()`；`reload_position()` 可重置占槽再查 |
| `QueryDumper` 无资金文件 | `recv` 未处理 `CUSCAP_STS` | 用 callback 类或扩展 dumper；或读 TD 日志 |
| Python 示例 segfault | `Td` 为 `nullptr` 仍继续用 | 构建 CTP；或改用 `TdRander` 仅测下单 |

扩展新柜台 query：在对应 `td_exchange_t.cpp` 重写 `do_query_action_with_id`，按 kind 调用厂商 `ReqQry*`，在 SPI 回调里填充 `query_*_t` 并 `receptor->recv(DEPTH_STS|POS_STS|…)`（参考 **CTP** / **REM**）。

---

## 自检清单

1. 对照上表检查每个 `lib/*.so` 是否存在（`ls src/adapters/<name>/<version>/lib/`）。
2. 重新配置：`cmake ..` 或 `bash scripts/build-centos7.sh`，确认无 `Skipping <name> adapter`（或已 `-DPLOUTUS_BUILD_<NAME>=OFF`）。
3. 构建 `ploutus` 后检查：`ls build/ploutus/*.so` 应包含已启用适配器的厂商库副本。
4. 校验 rpath：`readelf -d build/ploutus/libc_mod.so | grep -E 'RPATH|RUNPATH'` 应仅含 `$ORIGIN`，不含 `src/adapters` 绝对路径。
5. **libpcap**：`ldd build/ploutus/libcffexl2_api.so`（gxl2p）或 `liboescap_api.so` 若缺 `libpcap.so.0.8`，安装 `libpcap`（`bootstrap-centos7.sh` 已包含）并按上表处理 soname。
6. CTP 链接失败时：确认 `libthostmduserapi_se.so` 等符号链接已生成，必要时 `rm -rf build` 后重配。

---

## 相关文档

| 主题 | 文档 / 路径 |
|------|-------------|
| **能力矩阵** | [ADAPTERS.md](ADAPTERS.md) |
| **SDK 升级** | [ADAPTERS_UPGRADE.md](ADAPTERS_UPGRADE.md) |
| **新增适配器** | [CONTRIBUTING.md](CONTRIBUTING.md) |
| **排错（skip / nullptr）** | [TROUBLESHOOTING.md](TROUBLESHOOTING.md) |
| **文档总索引** | [docs/README.md](README.md) |

CMake 权威：`cmake/PloutusAdapter.cmake`、`src/adapters/*/CMakeLists.txt`（`*VER`、`VENDOR_LIBS`）。QUERY 示例：[query_contract.py](../src/examples/python/query_contract.py)、[query_position_real.py](../src/examples/python/query_position_real.py)。
