# include/ploutus — public headers

Stable, **project-owned** C++ headers for adapters and external integrators. Vendor SDK trees stay under `src/adapters/<vendor>/`.

## Layout

```
include/
  ploutus/          # #include <ploutus/...>
    time/           # symlinks → ../../src/core/<module>/
    interface/
    log/
    ...
```

`include/ploutus/<module>/` are symbolic links into `src/core/<module>/`. Implementation stays in `src/core/`; this tree is the **published include prefix** only.

Refresh symlinks after adding a module:

```bash
bash scripts/create-include-symlinks.sh
# or: cmake configure (ploutus_ensure_public_include_symlinks)
```

## CMake

`ploutus_core` (and through it `ploutus_live` / `ploutus_backtest`) and adapter targets get:

- `${PLOUTUS_PUBLIC_INCLUDE_DIR}` — repo-root `include/` (`ploutus/time/...`, etc.)
- `${PLOUTUS_CORE_DIR}` — core sources and generated protobuf headers

## Stable public API (symlinked modules)

| Module | Role | Example include |
|--------|------|-----------------|
| `time/` | Calendar, trading hours, clocks | `#include <ploutus/time/clock_t.h>` |
| `interface/` | `sender_i`, `receptor_i`, `lifecycle_i`, serializers | `#include <ploutus/interface/sender_i.h>` |
| `log/` | Logging | `#include <ploutus/log/logger_t.h>` |
| `protobuf/` | `msg_t`, generated proto headers | `#include <ploutus/protobuf/msg_t.h>` |
| `exchange/` | MD/TD exchange interfaces | `#include <ploutus/exchange/md_exchange_t.h>` |
| `types/` | 跨层共享数据类型（原生行情快照） | `#include <ploutus/types/market_data_t.h>` |
| `tools/` | 工具：tick / 查询落盘、条件单、Python 回调桥接、交易控制台 Tcon | `#include <ploutus/tools/td_console_t.h>` |
| `signal/` | Signal Server 与信号类型 | `#include <ploutus/signal/signal_server_t.h>` |
| `trade/` | Trade server, order handlers | `#include <ploutus/trade/server/trade_server_t.h>` |
| `runtime/` | 单线程执行器 `actor_t`、组件统一关停 `engine_t` | `#include <ploutus/runtime/engine_t.h>` |
| `monitor/` | 监控与告警：`alert_center_t`（节流、日志 / JSONL 出口） | `#include <ploutus/monitor/alert_center_t.h>` |
| `utils/` | Parsers, serializers | `#include <ploutus/utils/strategy_parser_t.h>` |
| `pricer/` | 策略与 Research 层（Strategy / pricer；非仅定价） | `#include <ploutus/pricer/strategy/regression_t.h>` |
| `backtest/` | 回测与仿真：`exchange/`（录播 Md、仿真 Td、`td_rander_t`）、`bridge/`（回测引擎） | `#include <ploutus/backtest/bridge/regression_fast_t.h>` |
| `conf/` | Configuration helpers | `#include <ploutus/conf/...>` |

## API policy

- **Stable:** headers under the modules above, included as `#include <ploutus/...>`. Breaking changes require discussion and version notes.
- **Internal (not symlinked):** `src/core/os/`, `src/core/db/`, `src/core/fix/`, and adapter-specific paths under `src/adapters/`. The `fix/` tree holds FIX message type headers for WIP code such as `broker_t.cpp` (not in default `ploutus_core` build).
- **Removed (2026):** the old `src/core/compat/ploutus/` shim tree is gone; utilities were inlined or replaced (e.g. `utils/endian_t.h`, `time/duration_t.h`, Boost.Filesystem / `boost::noncopyable`, spdlog/fmt in `log/logger_t.h`).
- **Vendor:** `include/ploutus/{ctp,rem,ustp,xtp}` 是指向 `src/adapters/<柜台>/` 的符号链接，只为 `#include <ploutus/ctp/td_exchange_t.h>` 这类适配器对外头文件；目录里的柜台 SDK 头文件（版本号子目录）不是公共 API，按适配器自己的 include 路径使用。
- **Middleware:** ZMQ / AMQP headers live under `src/middleware/zmq/` and `src/middleware/amqp/`; use `#include <zmq/...>` and `#include <amqp/...>` (not under `include/ploutus/`). See [ZMQ.md](../../docs/ZMQ.md), [AMQP.md](../../docs/AMQP.md).
- Promoting a new module: add `src/core/<name>/`, symlink via `scripts/create-include-symlinks.sh`, document the module in this file.
