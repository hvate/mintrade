# 柜台适配器能力矩阵（ADAPTERS）

> **本文件是适配器能力矩阵与 Python type 常量的权威说明。** SDK 放置见 [VENDOR_SDK.md](VENDOR_SDK.md)。

本文汇总 `src/adapters/` 下各厂商适配器在 ploutus 中的 **市场（期货 / 证券）**、**Md / Td 能力**、**L2 字段**、**query**、**Python type 常量**、**示例脚本** 与 **CentOS 7 默认构建**。

---

## 市场分类（期货 / 证券）

**图例**：**期货** = 商品/金融期货及期货期权；**证券** = A 股等现货及证券 L2；**期货+证券** = 同一适配器按连接参数切换；**L2 专用** = 本仓库中**仅 Md、无 Td**，主推 L2 / 交易所深度行情（仍归属期货或证券列）。

| 目录 | 市场 | 依据 / 连接要点 |
|------|------|-----------------|
| **ctp** | 期货 | 上期 CTP（`ThostFtdc*`） |
| **ustp** | 期货 | USTP 期货柜台 |
| **ustpl2** | 期货 · L2 专用 | USTP 交易所 L2，仅 Md |
| **dfitc** | 期货 | 飞马 XSPEED / X1；主 Md、L2 Md、X1 Td 均为期货 |
| **rem** | **期货+证券** | **Md**：`location=""`（默认）→ 期货（`EQS_FUTURE`）；`location="sh"` → 上证股票（`EQS_SH_STOCK`）。**Td**：`location`/`exchange` 为 `shfe`/`dce`/`zce`/`cffex`（期货）或 `sh`/`sz`（证券） |
| **xtp** | 证券 | 中泰 XTP 券商柜台 |
| **oes** | 证券 · L2 专用 | 宽睿 MDS（沪深 L2），仅 Md |
| **oescap** | 证券 · L2 专用 | OES CAP / MDS 证券 L2，仅 Md |
| **sipui** | 证券 · L2 专用 | SIPUI 沪深 L2 逐笔，仅 Md |
| **remd** | 证券 · L2 专用 | 盛立 REM **深度**（证券 L2：`REMD_DATA_SECURITY` 等）；交易仍用 `mkt.Td.REM` |
| **gxmd** | 期货 · L2 专用 | 国信期货行情（USTP/CFFEX 风格 L5），仅 Md |
| **gxl2p** | 期货 · L2 专用 | 中金所 L2（`libcffexl2_api.so`），仅 Md |
| **dcel2** | 期货 · L2 专用 | 大商所 L2，仅 Md |

---

## Python 工厂 type 速查

**迁移说明（2026-06）**：`new_md` / `new_td` 的 `type` 参数现为 **0 起连续编号**（Md **0–13**、Td **0–4**）。旧版 gap 编号及 L2 适配器曾用的 **22–30** 等整数 **不再有效**；请使用下表 `mkt.Md.*` / `mkt.Td.*` 常量（定义于 [`mkt.py`](../src/python/scripts/mkt.py)，工厂于 [`mkt.cpp`](../src/python/mkt.cpp)）。

### `mkt.Md`（`new_md`）

| 常量 | 值 | 适配器 | 市场 | 说明 |
|------|-----|--------|------|------|
| `CTP` | 0 | ctp | 期货 | 期货 L1 五档 |
| `USTP` | 1 | ustp | 期货 | 期货 L1 五档 |
| `XSPEED` | 2 | dfitc | 期货 | 飞马主柜台行情 |
| `XSPEED_L2` | 3 | dfitc `l2md` | 期货 | 飞马 L2 五档 |
| `REM` | 4 | rem | 期货+证券 | 盛立 REM；`location=""` 期货 / `"sh"` 股票 |
| `XTP` | 5 | xtp | 证券 | 中泰 XTP |
| `OES` | 6 | oes | 证券 · L2 专用 | 宽睿 MDS |
| `SIPUI` | 7 | sipui | 证券 · L2 专用 | SIPUI 沪深 L2 |
| `REMD` | 8 | remd | 证券 · L2 专用 | REM 证券深度 |
| `GXL2` | 9 | gxmd | 期货 · L2 专用 | 国信期货行情 |
| `GXL2P` | 10 | gxl2p | 期货 · L2 专用 | 中金所 L2 |
| `DCEL2` | 11 | dcel2 | 期货 · L2 专用 | 大商所 L2 |
| `OESCAP` | 12 | oescap | 证券 · L2 专用 | OES CAP |
| `USTPL2` | 13 | ustpl2 | 期货 · L2 专用 | USTP L2 |

### `mkt.Td`（`new_td`）

| 常量 | 值 | 适配器 | 市场 |
|------|-----|--------|------|
| `CTP` | 0 | ctp | 期货 |
| `USTP` | 1 | ustp | 期货 |
| `X1TD` | 2 | dfitc x1 | 期货 |
| `REM` | 3 | rem | 期货+证券 |
| `XTP` | 4 | xtp | 证券 |

**无 Td 的适配器**（仅 Md，按 Md type 升序）：dfitc 主/L2 行情 (2/3)、oes (6)、sipui (7)、remd (8)、gxmd (9)、gxl2p (10)、dcel2 (11)、oescap (12)、ustpl2 (13)。

---

## 总览矩阵

**范围**：仅含 [`mkt.cpp`](../src/python/mkt.cpp) `new_md` / `new_td` 中 `#ifdef PLOUTUS_BUILD_*` 可构建的适配器（当前 **13** 个目录，与 `src/adapters/` 一致）。

图例：**Md**/**Td** = 已实现；**—** = 无适配器；**L2pb** = 填充 `market_data_t` 的 `l2_snapshot` / `l2_best_order` / `l2_order` / `l2_trade`；**L5** = 仅 `bid`/`ask` Repeated 五档；**Query (Td)** 为摘要（**Pos**=持仓、**Cap**=资金、**Comm**=手续费、**Depth**=深度、**Instr**=合约、**Ord**=在途委托）；明细见下节 **[Td Query 能力矩阵](#td-query-能力query_order_tkind)** 与 [VENDOR_SDK § 查询](VENDOR_SDK.md#查询query_t与持仓--资金)。

| 目录 | 市场 | `PLOUTUS_BUILD_*` | Md type | Td type | Md | Td | 行情形态 | Query (Td) | 示例 (Py / C++) | EL7 默认 build |
|------|------|-------------------|---------|---------|----|----|----------|------------|-------------|----------------|
| **ctp** | 期货 | `CTP` | 0 | 0 | ✅ | ✅ | L5 | Pos·Cap·Comm·Depth·Instr·Ord | `test_ctp.py`；C++: `demo_ctp_live` (`--connect`) | ON |
| **ustp** | 期货 | `USTP` | 1 | 1 | ✅ | ✅ | L5 | Pos | `ustp.py`；C++: `demo_ustp_md_dump` | ON |
| **dfitc** | 期货 | `DFITC` | 2, 3 | 2 (X1) | ✅×2 | ✅ | L5 / L2 五档 | Pos·Cap·Instr·Ord | `dfitc.py`（XSPEED）；C++: `demo_dfitc_md_dump`；L2: `demo_md_l2_dump` (`dfitc_l2`) | ON（需三套 SDK） |
| **rem** | 期货+证券 | `REM` | 4 | 3 | ✅ | ✅ | L5 | Pos·Cap·Comm·Instr·Ord | Py: `rem.py`, `rem_md_depth.py`, `rem_trade.py`；C++: `demo_rem_md_dump`, `demo_rem_td_query` | ON |
| **xtp** | 证券 | `XTP` | 5 | 4 | ✅ | ✅ | L5 | Pos·Cap·Ord | `xtp.py`, `xtp_trade.py`；C++: `demo_xtp_md_dump` | ON |
| **oes** | 证券 · L2 专用 | `OES` | 6 | — | ✅ | — | **L2pb** | — | `oes.py`；C++: `demo_oes_md_dump` / `demo_md_l2_dump` (`oes`) | ON |
| **sipui** | 证券 · L2 专用 | `SIPUI` | 7 | — | ✅ | — | **L2pb** | — | `sipui.py`；C++: `demo_md_l2_dump` (`sipui`) | ON |
| **remd** | 证券 · L2 专用 | `REMD` | 8 | — | ✅ | — | **L2pb** | — | `remd.py`；C++: `demo_md_l2_dump` (`remd`) | ON |
| **gxmd** | 期货 · L2 专用 | `GXMD` | 9 | — | ✅ | — | L5 | — | `gxmd.py`；C++: `demo_md_l2_dump` (`gxmd`) | **OFF** |
| **gxl2p** | 期货 · L2 专用 | `GXL2P` | 10 | — | ✅ | — | L5 | — | `gxl2p.py`；C++: `demo_md_l2_dump` (`gxl2p`) | **OFF** |
| **dcel2** | 期货 · L2 专用 | `DCEL2` | 11 | — | ✅ | — | L5 | — | `dcel2.py`；C++: `demo_md_l2_dump` (`dcel2`) | **OFF** |
| **oescap** | 证券 · L2 专用 | `OESCAP` | 12 | — | ✅ | — | **L2pb** | — | `oescap.py`；C++: `demo_md_l2_dump` (`oescap`) | **OFF** |
| **ustpl2** | 期货 · L2 专用 | `USTPL2` | 13 | — | ✅ | — | L5 | — | `ustpl2.py`；C++: `demo_md_l2_dump` (`ustpl2`) | **OFF** |

**EL7 默认 OFF** 的适配器多因厂商预编译 `.so` 需要较高 **GLIBCXX**；启用：

```bash
bash scripts/build-centos7.sh -DPLOUTUS_BUILD_REMD=ON -DPLOUTUS_BUILD_GXL2P=ON
```

`build-minimal.sh` / `build-replay.sh` 会关闭 ustp/rem/xtp/oes 及全部 L2 行（仅保留 CTP + 核心）。

---

## Td Query 能力（`query_order_t.kind`）

通过 **Td** 发送 `QUE_ORD`（载荷 `query_order_t`），柜台 SPI 回调后以 `POS_STS` / `CUSCAP_STS` / `COMIS_STS` 等消息返回。proto 定义：[`query_t.proto`](../src/core/protobuf/query_t.proto)。

| `kind` | 含义 | Python `QueryDumper` | `Ts` 启动 `init_query` |
|--------|------|----------------------|-------------------------|
| `POSITION` (3) | **持仓 / 仓位** | `query_position()` | ✅ 自动查一次 |
| `CUSTOMERCAPITAL` (5) | **资金 / 账户权益** | —（需 callback 或扩展 dumper） | ✅ 自动查一次 |
| `COMMISS` (2) | **手续费率** | `query_comission(instr)` | — |
| `DEPTH` (0) | 深度 / 快照（经 TD，非 Md 订阅） | `query_depth()` | — |
| `INSTR` (1) | **合约 / 品种信息** | `query_instrument()` | — |
| `PLACEORDER` (4) | **在途委托** | — | — |

**仅 Md、无 Td** 的行（OES、SIPUI、REMD 等）不参与查询；持仓/资金须连对应 **Td**（如 CTP / REM / USTP）。

### 各 Td 适配器支持矩阵

实现于各 `src/adapters/*/td_exchange_t.cpp` 的 `do_query_action` / `do_query_action_with_id`；未重写则继承 ftdc 默认实现（返回 **-1** → `fail_query_send` → `*_STS` 且 `succeed=false`）。

| Td 适配器 | `mkt.Td.*` | 持仓 Pos | 资金 Cap | 手续费 Comm | 深度 Depth | 合约 Instr | 在途 Ord | 备注 |
|-----------|------------|:--------:|:--------:|:-----------:|:----------:|:----------:|:--------:|------|
| **CTP** | `CTP` (0) | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | 最全；见下方 CTP Td 要点与 `ctp/td_exchange_t.cpp` |
| **USTP** | `USTP` (1) | ✅ | ❌ | ❌ | ❌ | ❌ | ❌ | 仅 Pos；可按 `contract` 过滤 |
| **DFITC X1** | `X1TD` (2) | ✅ | ✅ | ❌ | ❌ | ✅ | ✅ | Comm/Depth 无 X1 API；Comm 见 REM/CTP |
| **REM** | `REM` (3) | ✅ | ✅ | ✅ | ❌ | ✅ | ✅ | `DEPTH` 不支持（用 `Md.REM`）；未实现 kind 返回 -1 并打 WARN |
| **XTP** | `XTP` (4) | ✅ | ✅ | ❌ | ❌ | ❌ | ✅ | Comm/Instr/Depth 无 Td API（Instr 用 `Md.XTP` QueryAllTickers；Depth 用 Md 订阅） |
| **TdRander** | 仿真 | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | 仅下单/成交 |

**示例脚本**（需可用 TD + 账号）：[`query_position_real.py`](../src/examples/python/query_position_real.py)（Pos）、[`query_contract.py`](../src/examples/python/query_contract.py)（Comm）、[`get_position_config.py`](../src/examples/python/get_position_config.py)（Comm + Pos）。**REM 专用**：C++ [`demo_rem_td_query`](../src/examples/cpp/demo_rem_td_query.cpp)（Pos·Instr·Comm 落盘/打印；`PLOUTUS_BUILD_REM=ON`）；Python [`rem_trade.py`](../src/examples/python/rem_trade.py) 为 Md+Td 报单示例（非 query）。调用链、流控与 `nullptr` 行为见 [VENDOR_SDK § 查询](VENDOR_SDK.md#查询query_t与持仓--资金)。

### CTP Td 行为要点（`ctp/td_exchange_t.cpp`）

| 主题 | 行为 |
|------|------|
| **单笔下单** | FTDC 模板在 `plc_mutex_` 内：生成 OrderRef → 登记 `ord2result_`/`ord2receptor_` → 同步推 `ORD_STS NEW` → `ReqOrderInsert` |
| **批量下单** | `BAT_PLC_ORD`：`msg_t.h` 标注仅 WIND；模板默认 `do_batch_place_order_action` 为空，**本仓库无实现插入** |
| **查询收尾** | SPI 流式 `find_pending_*` 累加；`bIsLast` 时 **`take_pending_*` 一次** 再 `OnRtnQueryResult`；失败走 `fail_query_rsp` |
| **撤单** | `ABT_ORD`：`exchange_id` = OrderSysID；交易所代码来自适配器 `id_jys[local_id]`（非 proto 独立字段） |
| **登录** | `OnRspUserLogin`：`id_ = atoi(MaxOrderRef)`；发 `ReqSettlementInfoConfirm` 后基类置 `login_finished_`（不等待结算确认回调） |

FTDC 映射表与锁见 [exchange/README.md §5](../src/core/exchange/README.md#5-ftdc-模板exchangeftdc)。

---

## L2 / 深度行情说明

ploutus 统一出口为 Protobuf [`market_data_t`](../src/core/protobuf/market_data_t.proto)（`PUB_MKT`）。

| 形态 | 字段 | 典型适配器 |
|------|------|------------|
| **L1 + 五档** | `lastprice`、`bid[]`/`ask[]`（最多 5 档） | CTP、REM、USTP、XTP、GXL2P、DCEL2、USTPL2、DFITC L2 |
| **L2 扩展 protobuf** | 上述 + `l2_snapshot`、`l2_best_order`、`l2_order`、`l2_trade` | **REMD**、**OES**、**SIPUI**、**OESCAP** |

Signal Server 因子（`signals.conf`）当前以 **L1/五档** 为主；使用 **逐笔 `l2_order`/`l2_trade`** 前须确认 Ss 算法是否读取对应字段（多数示例因子用 `bv`/`tv` 等 L1 变量）。

### REM vs REMD

| | **rem** (`Md.REM`) | **remd** (`Md.REMD`) |
|--|-------------------|----------------------|
| 市场 | **期货+证券**（Md：`location=""` 期货 / `"sh"` 上证股票；Td：`exchange` 为 `shfe`/`dce`/… 或 `sh`/`sz`） | **证券 · L2 专用**（沪深 L2 深度；SDK 亦定义期货/期权快照类型，本适配器未处理） |
| 用途 | 标准 REM 行情 + **Td** | 盛立 **深度** 行情，**仅 Md** |
| 交易 | `mkt.Td.REM` | 交易仍用 REM Td，行情改用 REMD Md |
| 深度 | **Md 订阅**（`OnQuoteUpdated` → `to_l5_market_data_t` → 五档 `bid`/`ask`）；**Td 不支持 `DEPTH` query** | L2 protobuf（`l2_snapshot` 等） |
| L2pb | 否（L5） | 是 |

**REM 期货 L5 深度**（经 Md，非 Td `query_depth()`）：

| | Python | C++ |
|--|--------|-----|
| 标准行情落盘 | [`rem.py`](../src/examples/python/rem.py) | [`demo_rem_md_dump`](../src/examples/cpp/demo_rem_md_dump.cpp) |
| L5 深度说明/示例 | [`rem_md_depth.py`](../src/examples/python/rem_md_depth.py) | 同上（`TickDumper` 管线） |
| Td 查询（Pos·Cap·Comm·Instr·Ord） | 通用 `query_*.py`（`mkt.Td.REM`） | [`demo_rem_td_query`](../src/examples/cpp/demo_rem_td_query.cpp)（Pos·Instr·Comm） |
| 报单 | [`rem_trade.py`](../src/examples/python/rem_trade.py) | — |

勿对 REM Td 发 `query_depth()`；期货五档请订阅 `mkt.Md.REM`。

---

## 最小 Md + TickDumper 模板（L2 / 深度）

仓库内 **无** 各 L2 柜台专用示例时，可复制 [`md_l2_template.py`](../src/examples/python/md_l2_template.py) 或按下述改写（替换 `type` 与连接参数）：

```python
#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import mkt, db, prc, log

# 示例：REMD 深度（需 SDK + -DPLOUTUS_BUILD_REMD=ON）
MD_TYPE = mkt.Md.REMD   # XSPEED_L2→3, OES→6, SIPUI→7, GXL2P→10, OESCAP→12 …
IP = "tcp://your-front:port"
USER = "your_user"
PASSWORD = "your_password"
BROKER = ""             # 部分柜台需要 broker / location
LOCATION = ""

log.reset("", log.VERBOSE)
md = mkt.Md(ip=IP, broker=BROKER, user=USER, password=PASSWORD,
            location=LOCATION, type=MD_TYPE)
fs = db.FileSysDb("l2_futures")

with open("instrs.txt") as f:
    for line in f:
        instr = line.strip()
        if instr:
            prc.TickDumper(md, fs, instr)

md.run()
```

运行：

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/md_l2_template.py
```

**检查 L2 是否落盘**：用 `binary2mddata.py` 或解析 journal，查看 `HasField('l2_order')` 等（OES/REMD 类适配器）。

### Python 各柜台环境变量

除 `md_l2_template.py` 外，各柜台有独立脚本（共享 [`adapter_md_dump.py`](../src/examples/python/adapter_md_dump.py)）：

| 脚本 | 必填环境变量 | 可选 |
|------|-------------|------|
| `oes.py` | `PLOUTUS_OES_MD_IP`, `_USER`, `_PASSWORD` | `_DB`（默认 `oes_db`） |
| `sipui.py` | `PLOUTUS_SIPUI_MD_*` | — |
| `remd.py` | `PLOUTUS_REMD_MD_*` | `_BROKER`, `_LOCATION` |
| `dfitc.py` | `PLOUTUS_DFITC_MD_*` | `_BROKER` |
| `gxmd.py` / `gxl2p.py` / `dcel2.py` / `oescap.py` / `ustpl2.py` | `PLOUTUS_<VENDOR>_MD_*` | `_BROKER`, `_LOCATION` |

C++ 对等：`demo_oes_md_dump`、`demo_dfitc_md_dump`、统一 `demo_md_l2_dump`（`PLOUTUS_MD_L2_VENDOR`）。

### 启用 REMD 示例流程

```bash
# 1. 放置 SDK：src/adapters/remd/v1.0/{include,lib/libremd_api.so}
bash scripts/build-centos7.sh -DPLOUTUS_BUILD_REMD=ON
# 2. 编辑 md_l2_template.py 中 IP/USER/PASSWORD/instrs.txt
bash scripts/run-ploutus.sh python2 src/examples/python/md_l2_template.py
```

**gxl2p / oescap**：另需 `bash scripts/check-libpcap.sh --fix`（见 [TROUBLESHOOTING.md](TROUBLESHOOTING.md)）。

---

## DFITC 三件套

`PLOUTUS_BUILD_DFITC=ON` 时 **必须** 同时存在三个版本目录（缺一整个 dfitc 被 skip）：

| Md type | 类 | SDK 目录 |
|---------|-----|----------|
| `XSPEED` (2) | 主柜台 Md | `DFITCVER` → `v1.4.1.5` |
| `XSPEED_L2` (3) | L2 五档 Md | `L2FITCVER` → `l2v1.1.5.1` |
| — | `X1TD` Td (2) | `X1FITCVER` → `x1v1.5.0.11` |

---

## 中间件（非 adapters 目录）

| 组件 | Python | 说明 |
|------|--------|------|
| ZMQ | `ZmqSvr` / `ZmqMd` | 上游任意 `Md` → 客户端；见 [ZMQ.md](ZMQ.md) |
| AMQP | `AmqSvr` / `AmqMd` | 同上；见 [AMQP.md](AMQP.md) |
| 回放 | `MdReplayer` | 文件 tick，无 SDK |

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **SDK 放置** | [VENDOR_SDK.md](VENDOR_SDK.md) |
| **SDK 升级** | [ADAPTERS_UPGRADE.md](ADAPTERS_UPGRADE.md) |
| **中间件 Md** | [ZMQ.md](ZMQ.md)、[AMQP.md](AMQP.md) |
| **示例覆盖度** | [src/examples/README.md](../src/examples/README.md) |
| **L2 模板** | [md_l2_template.py](../src/examples/python/md_l2_template.py) |
| **新增适配器** | [CONTRIBUTING.md](CONTRIBUTING.md) |
| **文档总索引** | [docs/README.md](README.md) |
