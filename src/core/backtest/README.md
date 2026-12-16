# 回测与仿真（`src/core/backtest/`）

这里只放回测、录播回放和联调用的代码。实盘用到的是 [`src/core/exchange/`](../exchange/)（订阅登记、行情主备、FTDC 模板）和 [`src/adapters/`](../../adapters/)；策略、信号、Trade Server 等实盘和回测共用的模块不在这里。

| 子目录 | 内容 | 命名空间 | 详细说明 |
|--------|------|----------|----------|
| [`exchange/`](exchange/) | `md_replayer_t`（录播 Md）、`td_sim_i` + `td_market_t` / `td_pats_t`（仿真 Td）、`td_rander_t`（随机回报，Ts 压测） | `ploutus::exchange` | [exchange/README.md](../exchange/README.md) §2–§4（消息流和实盘组件写在一起） |
| [`bridge/`](bridge/) | `bridge_t`、`bridge_marketdata_t`、`regression_host_t`、`regression_fast_t`、`regression_v3_t`（回测引擎） | `ploutus::bridge` | [bridge/README.md](bridge/README.md) |

## 包含方式

```cpp
#include "ploutus/backtest/exchange/td_market_t.h"
#include "ploutus/backtest/bridge/regression_fast_t.h"
```

`include/ploutus/backtest` 是指向本目录的 symlink（CMake 配置时自动创建，或 `bash scripts/create-include-symlinks.sh`）。

旧路径 `ploutus/exchange/{md_replayer_t,td_sim_i,td_market_t,td_pats_t,td_rander_t}.h` 和 `ploutus/bridge/*.h` 的转发头已删除，只能用 `ploutus/backtest/...`。命名空间没有改。

## 构建、测试、示例

| | 位置 |
|--|------|
| 编译 | 编入 `ploutus_core`（[`src/core/CMakeLists.txt`](../CMakeLists.txt)） |
| 单测 | [`tests/backtest/`](../../../tests/backtest/)（`[bridge]`、`[md_replayer]`、`[td_rander]`、`[td_pats]` 等标签） |
| C++ 示例 | [`src/examples/cpp/backtest/`](../../examples/cpp/backtest/) |
| Python 示例 | [`src/examples/python/backtest/`](../../examples/python/backtest/) |
| Python 绑定 | `mkt.MdReplayer` / `mkt.TdRander`（[`mkt.cpp`](../../python/mkt.cpp)）、`simulator.TdMarket` / `TdPats`（[`simulator.cpp`](../../python/simulator.cpp)）、`backtest.*`（[`backtest.cpp`](../../python/backtest.cpp)） |

回测路径 A/B 的完整流程见 [BACKTEST.md](../../../docs/BACKTEST.md)。
