# CI 与录播回放冒烟（Replay Smoke）

说明如何在 **无厂商 SDK / 无实盘** 条件下，用固定极小录播样本验证 **`MdReplayer` → 读 tick** 链路；以及如何与 [GitHub Actions CI](../.github/workflows/ci.yml) 对齐。

录播文件 **不提交 Git**（见 [`.gitignore`](../.gitignore) `replayed_futures/*`），CI 与本地均 **现场生成** 小样。

---

## 录播格式（摘要）

| 项 | 说明 |
|----|------|
| 文件布局 | **4 字节小端长度 + `market_data_t` protobuf** |
| 生成 | [`generate_replay_sample.py`](../src/examples/python/backtest/generate_replay_sample.py) |
| 校验 | [`verify_replay_sample.py`](../src/examples/python/backtest/verify_replay_sample.py) |
| 消费 | [`replay.py`](../src/examples/python/backtest/replay.py)（`MdReplayer` + `TickDumper`）、因子回测见 [BACKTEST.md](BACKTEST.md) |

默认路径：`src/examples/python/replayed_futures/20161111.new`（`ploutus_env.replay_file()`）。

**与 conf 对齐**：`market_data.contract` 须与 [CONFIG.md](CONFIG.md) 中 `symbol_list.conf` 一致。因子回测推荐 **`rb1705`**（与仓库示例 conf 一致）；入门 `replay.py` 仅落盘时可使用任意 contract 字符串。

---

## 本地三步冒烟

在仓库根、已完成 **`bash scripts/build-centos7.sh`**（或 `build-minimal.sh`）后：

### 1. 生成小样（与 symbol_list 对齐）

```bash
bash scripts/run-ploutus.sh python2 -c "
import os, sys
sys.path.insert(0, 'src/examples/python')
import ploutus_env
ploutus_env.setup()
import generate_replay_sample as g
g.CONTRACT = 'rb1705'
g.TRADINGDAY = '20161111'
g.NUM_TICKS = 40
g.write_replay(ploutus_env.replay_file(), 40, 3200.0)
print('wrote', ploutus_env.replay_file())
"
```

或短命令（默认脚本内 `CONTRACT=rb1701`，**因子路径请先改 contract**）：

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/generate_replay_sample.py
```

### 2. 校验文件

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/verify_replay_sample.py
```

应打印 `tick_count` > 0 及首尾 tick 字段。

### 3. 跑通 MdReplayer

**最小**（只读文件、不依赖落盘目录权限）：

```bash
bash scripts/run-ploutus.sh python2 -c "
import sys
sys.path.insert(0, 'src/examples/python')
import ploutus_env
ploutus_env.setup()
from ploutus import mkt
md = mkt.MdReplayer([ploutus_env.replay_file()])
md.run()
print('OK: MdReplayer finished')
"
```

**完整**（与入门示例一致，写 journal）：

```bash
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/replay.py
```

C++ 等价：`bash scripts/run-cpp-demos.sh`（内部会生成 `rb20161111.new` 并跑 `demo_*`）。

---

## CI 中的 Replay Smoke

[`.github/workflows/ci.yml`](../.github/workflows/ci.yml) 在 **`Python smoke (libc_mod load)`** 之后增加 **Replay smoke** 步骤，逻辑与上文 1–3 一致（生成 `rb1705` + verify + `MdReplayer.run()`）。

| 步骤 | 验证点 |
|------|--------|
| 已有 `build/ploutus/libc_mod.so` | 构建成功 |
| 已有 `run-ploutus.sh` 加载扩展 | 运行时库正确 |
| **Replay smoke** | protobuf 生成/解析、Python 绑定、`MdReplayer` 读文件结束 |

CI **不**跑完整 `replay.py` 落盘（避免写仓库外路径差异）；**不**依赖 CTP SDK。

---

## 环境变量

| 变量 | 默认 | 说明 |
|------|------|------|
| `PLOUTUS_REPLAY_DIR` | `src/examples/python/replayed_futures` | 录播目录 |
| `PLOUTUS_REPLAY_FILE` | `20161111.new` | 默认文件名 |
| `PLOUTUS_HOME` | `build/ploutus` | 须含 `libc_mod.so` |

见 [`ploutus_env.py`](../src/examples/python/ploutus_env.py)、[scripts/README.md](../scripts/README.md)。

---

## 故障排查

| 现象 | 处理 |
|------|------|
| `libc_mod.so not found` | 先 `bash scripts/build-centos7.sh` |
| `tick_count: 0` | 重新运行生成步骤；检查 `PLOUTUS_REPLAY_*` |
| `MdReplayer` 卡住 | 检查录播文件是否损坏；用 `verify_replay_sample.py` |
| 因子回测无成交 / PnL=0 | contract 与 `symbol_list.conf` 不一致；见 [CONFIG.md](CONFIG.md) |

更多：[TROUBLESHOOTING.md](TROUBLESHOOTING.md)。

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **带因子回测** | [BACKTEST.md](BACKTEST.md) |
| **四类 conf 对齐** | [CONFIG.md](CONFIG.md) |
| **录播格式 / Protobuf** | [PROTOBUF.md](PROTOBUF.md) |
| **排错** | [TROUBLESHOOTING.md](TROUBLESHOOTING.md) |
| **C++ demo** | [src/examples/cpp/README.md](../src/examples/cpp/README.md) |
| **文档总索引** | [docs/README.md](README.md) |
