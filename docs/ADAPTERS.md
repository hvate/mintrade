# 柜台适配器能力矩阵（ADAPTERS）

> **本文件是适配器能力矩阵、Python type 常量与已移除适配器的权威说明。** SDK 放置见 [VENDOR_SDK.md](VENDOR_SDK.md)。

本文汇总 `src/adapters/` 下各厂商适配器在 ploutus 中的 **Md / Td 能力**、**L2 字段**、**query**、**Python type 常量**、**示例脚本** 与 **CentOS 7 默认构建**。

---

## Python 工厂 type 速查

### `mkt.Md`（`new_md`）

| 常量 | 值 | 适配器 | 说明 |
|------|-----|--------|------|
| `CTP` | 0 | ctp | 期货 L1 五档 |
| `USTP` | 3 | ustp | 期货 |
| `XSPEED` | 5 | dfitc | 飞马主柜台行情 |
| `XSPEED_L2` | 6 | dfitc `l2md` | 飞马 L2 五档 |
| `REM` | 9 | rem | 盛立 REM |
| `XTP` | 10 | xtp | 中泰证券 |
| `OES` | 22 | oes | 宽睿 MDS（证券） |
| `SIPUI` | 23 | sipui | SIPUI |
| `REMD` | 24 | remd | REM **深度** |
| `GXL2` | 26 | gxmd | 国信行情 |
| `GXL2P` | 27 | gxl2p | 中金所 L2 |
| `DCEL2` | 28 | dcel2 | 大商所 L2 |
| `OESCAP` | 29 | oescap | OES CAP |
| `USTPL2` | 30 | ustpl2 | USTP L2 |

已移除 type 见 [§ 已移除适配器](#已移除适配器)（Md → `fail_md`；Td type=1 → `fail_td`）。`mkt.py` 中**无**对应 `Md.*` / `Td.*` 常量。

### `mkt.Td`（`new_td`）

| 常量 | 值 | 适配器 |
|------|-----|--------|
| `CTP` | 0 | ctp |
| `USTP` | 3 | ustp |
| `X1TD` | 6 | dfitc x1 |
| `REM` | 9 | rem |
| `XTP` | 10 | xtp |

**无 Td 的适配器**（仅 Md）：oes、oescap、remd、sipui、gxmd、gxl2p、dcel2、ustpl2、dfitc 主/L2 行情。

---

## 总览矩阵

**范围**：仅含 [`mkt.cpp`](../src/python/mkt.cpp) `new_md` / `new_td` 中 `#ifdef PLOUTUS_BUILD_*` 可构建的适配器；已移除 type **不在此表**（见 [§ 已移除适配器](#已移除适配器)）。

图例：**Md**/**Td** = 已实现；**—** = 无适配器；**L2pb** = 填充 `market_data_t` 的 `l2_snapshot` / `l2_best_order` / `l2_order` / `l2_trade`；**L5** = 仅 `bid`/`ask` Repeated 五档；**Query** 见 [VENDOR_SDK](VENDOR_SDK.md)。

| 目录 | `PLOUTUS_BUILD_*` | Md type | Td type | Md | Td | 行情形态 | Query (Td) | Python 示例 | EL7 默认 build |
|------|-------------------|---------|---------|----|----|----------|------------|-------------|----------------|
| **ctp** | `CTP` | 0 | 0 | ✅ | ✅ | L5 | 全量 | `test_ctp.py` | ON |
| **ustp** | `USTP` | 3 | 3 | ✅ | ✅ | L5 | POSITION | `ustp.py` | ON |
| **dfitc** | `DFITC` | 5, 6 | 6 (X1) | ✅×2 | ✅ | L5 / L2 五档 | — | — | ON（需三套 SDK） |
| **rem** | `REM` | 9 | 9 | ✅ | ✅ | L5 | 部分 | `rem.py`, `rem_trade.py` | ON |
| **xtp** | `XTP` | 10 | 10 | ✅ | ✅ | L5 | — | `xtp.py`, `xtp_trade.py` | ON |
| **oes** | `OES` | 22 | — | ✅ | — | **L2pb** | — | `oes.py` | ON |
| **sipui** | `SIPUI` | 23 | — | ✅ | — | **L2pb** | — | — | ON |
| **remd** | `REMD` | 24 | — | ✅ | — | **L2pb** | — | — | ON |
| **gxmd** | `GXMD` | 26 | — | ✅ | — | L5 | — | — | **OFF** |
| **gxl2p** | `GXL2P` | 27 | — | ✅ | — | L5 | — | — | **OFF** |
| **dcel2** | `DCEL2` | 28 | — | ✅ | — | L5 | — | — | **OFF** |
| **oescap** | `OESCAP` | 29 | — | ✅ | — | **L2pb** | — | — | **OFF** |
| **ustpl2** | `USTPL2` | 30 | — | ✅ | — | L5 | — | — | **OFF** |

**EL7 默认 OFF** 的适配器多因厂商预编译 `.so` 需要较高 **GLIBCXX**；启用：

```bash
bash scripts/build-centos7.sh -DPLOUTUS_BUILD_REMD=ON -DPLOUTUS_BUILD_GXL2P=ON
```

`build-minimal.sh` / `build-replay.sh` 会关闭 ustp/rem/xtp/oes 及全部 L2 行（仅保留 CTP + 核心）。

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
| 用途 | 标准 REM 行情 + **Td** | 盛立 **深度** 行情，**仅 Md** |
| 交易 | `mkt.Td.REM` | 交易仍用 REM Td，行情改用 REMD Md |
| L2pb | 否（L5） | 是 |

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
MD_TYPE = mkt.Md.REMD   # OES→22, SIPUI→23, OESCAP→29, XSPEED_L2→6, GXL2P→27 …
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
| `XSPEED` (5) | 主柜台 Md | `DFITCVER` → `v1.4.1.5` |
| `XSPEED_L2` (6) | L2 五档 Md | `L2FITCVER` → `l2v1.1.5.1` |
| — | `X1TD` Td | `X1FITCVER` → `x1v1.5.0.11` |

---

## 中间件（非 adapters 目录）

| 组件 | Python | 说明 |
|------|--------|------|
| ZMQ | `ZmqSvr` / `ZmqMd` | 上游任意 `Md` → 客户端；见 [ZMQ.md](ZMQ.md) |
| AMQP | `AmqSvr` / `AmqMd` | 同上；见 [AMQP.md](AMQP.md) |
| 回放 | `MdReplayer` | 文件 tick，无 SDK |

---

## 已移除适配器

实现见 [`src/python/mkt.cpp`](../src/python/mkt.cpp) 中 `new_md` / `new_td` 与 `fail_md` / `fail_td`。**当前树中无**对应 `src/adapters/` 目录，也**无** `PLOUTUS_BUILD_*` 选项；放置厂商 `.so` 无法恢复。

### 调用行为

| 步骤 | Md（`new_md`） | Td（`new_td`） |
|------|----------------|----------------|
| C++ | `fail_*` 打 **erro** 日志（含 message 与 `type=`），释放句柄指针，返回 **`nullptr`** | 同上 |
| Python | `Md.__init__` 调用 `_require_handle` → 立刻 **`RuntimeError`**（提示查上方日志） | **`Td` 无 `_require_handle`**；`nullptr` 可能延迟到 `Ts` / `QueryDumper` / `send` 才暴露 |

勿在策略中硬编码下列 type；改用 [§ Python 工厂 type 速查](#python-工厂-type-速查) 中仍启用的常量。

### Md（`new_md`）

| type | 名称 | `fail_md` 日志 message | Python 常量 | 状态 |
|------|------|------------------------|-------------|------|
| 1 | LTS（华宝） | `LTS/LTS_L2 adapters removed` | — | **REMOVED** |
| 2 | LTS_L2（华宝 L2） | `LTS/LTS_L2 adapters removed` | — | **REMOVED** |
| 4 | HTJS（恒生上期所旧 UDP） | `HTJS/GVA/HXMD adapters removed` | — | **REMOVED** |
| 13 | MA（金证/金仕达行情） | `MA adapter removed` | — | **REMOVED** |
| 20 | GVA（Guava 2014 组播） | `HTJS/GVA/HXMD adapters removed` | — | **REMOVED** |
| 25 | HXMD（第三方行情 SDK） | `HTJS/GVA/HXMD adapters removed` | — | **REMOVED** |

### Td（`new_td`）

| type | 名称 | `fail_td` 日志 message | Python 常量 | 状态 |
|------|------|------------------------|-------------|------|
| 1 | LTS（华宝交易） | `LTS adapter removed` | — | **REMOVED** |

### 其它已删接口

| 原接口 | 说明 |
|--------|------|
| `mkt.Qd(...)` / `new_lts_qd` | LTS 查询；**已从绑定导出删除**，无 Python 包装 |

与 [README.md](../README.md) §「已移除的适配器」、[VENDOR_SDK.md](VENDOR_SDK.md) §「已从仓库移除的柜台」交叉引用；**以本节 type / message 表为准**。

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
