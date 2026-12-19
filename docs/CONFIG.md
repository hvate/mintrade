# 配置文件说明（CONFIG）

> **本文件是 ploutus 运行时配置的权威说明**：四类 JSON conf（`signals` / `symbol` / `strategy` / `risk`）、CTP 连接 JSON、辅助模板与 fixtures。回测上下文与对齐清单见 [BACKTEST.md](BACKTEST.md) §7。

示例配置目录：**[`config/`](../config/)**。Python 通过 `ploutus_env.config_path(...)`、C++ demo 通过 `demo_common.hpp` 的 `config_dir()` 解析路径，两者默认都是仓库根 `config/`，换目录时设 `PLOUTUS_CONFIG_DIR`。

---

## config 目录总览

本表仅列 **可提交 Git 的模板**（`*.example.*`）。复制改名后填入本地值即可生成运行时 conf；**生产 JSON 须删除 `_meta` 块**。运行时文件（`signals.conf`、`ctp_config.json`、`instrs.txt`、`fixtures/` 等）的加载方式见 [路径解析与加载方式](#路径解析与加载方式)，字段说明见下文各专章。

| 模板文件 | 复制为 | 用途 |
|----------|--------|------|
| [`signals.example.conf`](../config/signals.example.conf) | `signals.conf` | Signal Server 因子定义（`_meta` 注释全字段） |
| [`symbol_list.example.conf`](../config/symbol_list.example.conf) | `symbol_list.conf` | port → 合约/乘数/手续费 |
| [`strategy_info.example.conf`](../config/strategy_info.example.conf) | `strategy_info.conf` | 完整策略参数（回测/联调首选） |
| [`strategy.example.conf`](../config/strategy.example.conf) | `strategy.conf` | 最小 Ts 骨架 stub（`rb.1`） |
| [`risk.example.conf`](../config/risk.example.conf) | `risk.conf` | Trade Server 风控与保证金 |
| [`ctp_config.example.json`](../config/ctp_config.example.json) | `config/ctp_config.json`（`chmod 600`，不进 git） | 柜台账号文件：C++ CTP demo 与 Python [`ploutus.accounts`](#ctp_configjson) 共用；见 [ctp_config.json](#ctp_configjson) |
| [`ctp_config.multi.example.json`](../config/ctp_config.multi.example.json) | 同上 | 多个交易账户的写法（`run.accounts`），见 [多个交易账户](#多个交易账户c-demo_ctp_live) |
| [`instrs.example.txt`](../config/instrs.example.txt) | `instrs.txt` | 中间件 Md 订阅合约列表（每行一个合约代码） |

```bash
cp config/signals.example.conf config/signals.conf
cp config/symbol_list.example.conf config/symbol_list.conf
cp config/strategy_info.example.conf config/strategy_info.conf
cp config/risk.example.conf config/risk.conf
cp config/instrs.example.txt config/instrs.txt
cp config/ctp_config.example.json config/ctp_config.json && chmod 600 config/ctp_config.json   # 填真实账号
```

### 模板 vs 运行时配置

| 模式 | 文件 | 建议 |
|------|------|------|
| **可提交 Git 的模板** | `*.example.conf`、`*.example.json` | 保留占位符（`YOUR_*`）；`_meta` 块仅供阅读，**生产 JSON 须删除** |
| **本地运行时** | `signals.conf`、`symbol_list.conf`、`strategy_info.conf`、`risk.conf`、`ctp_config.json` | 含真实合约/限额/账号；账号文件 `ctp_config.json` 被根 [`.gitignore`](../.gitignore) 忽略，权限须为 600 |
| **演示 stub** | `strategy.conf` 内 `rb.1` / `rb.test` | 缺 `trading_hours` 等字段，**勿作生产模板** |

### `.gitignore`（凭证 JSON）

根目录 [`.gitignore`](../.gitignore) 忽略下列本地文件（模板 [`ctp_config.example.json`](../config/ctp_config.example.json) 仍跟踪）：

```gitignore
/config/ctp_config.json
/config/ploutus.json
/config/template.json
```

这三个文件以前被 git 跟踪、含真实账号密码，示例脚本和 `tool.py` 里也写死过账号；现已从仓库删除，账号改由本地账号文件或环境变量提供（见 [ctp_config.json](#ctp_configjson)）。**旧密码仍在 git 历史和远端仓库里，必须到柜台改密码**。`risk.conf` / `symbol_list.conf` 等可按需自行追加忽略规则。

---

## 路径解析与加载方式

### Python：`ploutus_env.config_path`

[`ploutus_env.config_path()`](../src/examples/python/ploutus_env.py) 将文件名拼到配置目录：

```python
import ploutus_env
ploutus_env.setup()
from ploutus import conf

# 推荐：指向仓库 config/
export PLOUTUS_CONFIG_DIR=/path/to/conf   # 可选，默认仓库根 config/

conf.add("signal", ploutus_env.config_path("signals.conf"))
conf.add("symbol", ploutus_env.config_path("symbol_list.conf"))
conf.add("strategy", ploutus_env.config_path("strategy_info.conf"))  # 或 strategy.conf
conf.add("risk", ploutus_env.config_path("risk.conf"))
```

| 环境变量 | 默认 | 说明 |
|----------|------|------|
| `PLOUTUS_CONFIG_DIR` | 仓库根 `config/` | 换一套 conf 时设为其目录；勿指向 `build/ploutus` |
| `PLOUTUS_CTP_CONFIG` | — | CTP JSON 路径（见 [ctp_config.json](#ctp_configjson)）；不经 `conf.add` |

C++ demo 默认同样是仓库根 `config/`（见 [`demo_common.hpp`](../src/examples/cpp/demo_common.hpp)；相对路径按 cwd → 仓库根解析，从 `build/bin/` 运行也能找到）。录播目录与 conf 目录无关：默认 `src/examples/python/replayed_futures`，`PLOUTUS_REPLAY_DIR` 可改。

### `conf.add` 注册名与解析器

| `conf.add` 名 | 典型文件 | 解析器 | 消费者 |
|---------------|----------|--------|--------|
| `signal` | `signals.conf` | `signal_parser_t` | Signal Server（`signal_server_t`） |
| `symbol` | `symbol_list.conf` | `symbol_parser_t` | Ss、regression、`order_ledger_t`（Ts 限价配置） |
| `strategy` | `strategy_info.conf` / `strategy.conf` | `strategy_parser_t` | `regression_t::init()`、`prc.Strategy` |
| `risk` | `risk.conf` | `risk_config_t::parse` | Ts：`order_ledger_t`（账本 / 规则链）、`account_guard_t`（账户关卡） |
| `vars` | `all_vars_list.conf` | 通用 `conf_t` | 仅 `test_conf.py` 演示 `conf.dump` |

`conf.merge(name, path)` 可叠加同名校验块；`conf.dump(name, path)` 导出合并结果（见 [`test_conf.py`](../src/examples/python/tools/test_conf.py)）。

### JSON 解析规则

C++ 侧所有 conf 与 CTP JSON 都经 `ploutus::json`（仓库自带 simdjson 5.4.1，见 [`src/core/json/json.h`](../src/core/json/json.h)）读入。为兼容原 jsoncpp 的写法，读入时：

| 写法 | 处理 |
|------|------|
| UTF-8 BOM | 去掉 |
| `//` 行注释、`/* */` 块注释 | 当作空白 |
| 对象/数组末尾多余的逗号 | 去掉 |
| 同一对象里重复的键 | **后出现的覆盖前面的**，并打 WARN（带键路径），便于找出写重的地方 |
| 根值之后还有别的内容（如两个对象首尾相接） | **解析失败**（jsoncpp 会忽略后面的内容，现在更严格） |

解析失败时 `conf_t` 打 WARN `Failed to load configuration file=... error=...`，按空对象处理（取值全部落到默认值）；CTP demo 读 `ctp_config.json` 失败会直接报错退出。

取值沿用 jsoncpp 规则：缺键或 `null` 给默认值；实数转整数截断、超出范围抛异常；bool 与数值互转；数值转字符串用最短的往返表示。字符串转数值、对象/数组转标量会抛 `std::runtime_error`，日志里能看到出错的键。`conf.dump` 按键名排序输出（3 空格缩进）。

### 四类 conf 与 CTP / 其它文件的关系

```mermaid
flowchart TB
    subgraph conf_add["conf.add 加载（策略链路）"]
        sig["signals.conf"]
        sl["symbol_list.conf"]
        strat["strategy_info.conf / strategy.conf"]
        risk["risk.conf"]
    end

    subgraph env["环境变量 / 直读"]
        ctp["ctp_config.json（600）\nPLOUTUS_CTP_CONFIG"]
        instrs["instrs.txt\nopen()"]
    end

    tick["tick / 实盘行情\nmarket_data.contract"]
    md["Md 适配器\nCTP / ZMQ / AMQP"]

    ctp --> md
    instrs --> md
    tick --> sl
    sig --> sl
    strat --> sig
    strat --> sl
    risk --> sl
```

要点：

- **策略全链路**（Ss → Strategy → Ts）只需四类 conf + 录播 tick；**不**读取 `ctp_config.json`。
- **实盘/CTP demo** 额外需要账号：C++ demo 读 `PLOUTUS_CTP_CONFIG`（或 `PLOUTUS_CTP_MD_*` / `PLOUTUS_CTP_TD_*` 环境变量），Python 柜台脚本经 `ploutus.accounts` 读同一个账号文件（或 `PLOUTUS_ACCOUNT_*` 环境变量）；布局见 [`ctp_config.example.json`](../config/ctp_config.example.json)。
- **`instrs.txt`** 供 `zmqmd.py`、`amqmd.py` 等订阅列表，**不**经过 `conf_parser_t`。
- **`all_vars_list.conf`** 与四类 conf 无交叉引用，仅演示配置合并。

### `strategy.conf` 与 `strategy_info.conf`

二者格式相同（顶层键 = 策略名）。仓库内差异：

| 文件 | 内容 | 典型脚本 |
|------|------|----------|
| **`strategy_info.conf`** | 含完整 `regression.smoke`（`trading_hours`、`model_type`、`big_sig_*` 等） | `run_factor_*.py`、`dump_market_update.py` |
| **`strategy.conf`** | 与上类似，另含 **`rb.1` / `rb.test` 最小 stub**（缺 `model_type`、`trading_hours` 等） | `trade_server.py` |

生产环境请以 **`strategy_info.conf` 完整字段** 为模板；stub 策略仅用于 Ts 骨架联调。

---

## 跨文件依赖（四类 conf）

四份 conf **必须交叉引用一致**，否则 Ss 无法算因子、策略无法订阅、或 Ts 拒单。

```mermaid
flowchart TB
    tick["tick / 实盘行情\nmarket_data.contract"]
    sl["symbol_list.conf\nport → contract"]
    sig["signals.conf\n因子名 → port + var/..."]
    strat["strategy_info.conf\ntrade_symbol + signals 系数"]
    risk["risk.conf\nmax_size / margin（按 port）"]

    tick -->|"contract 一致"| sl
    sig -->|"port"| sl
    strat -->|"trade_symbol"| sl
    strat -->|"signals 键名"| sig
    risk -->|"port → contract"| sl
```

| # | 规则 |
|---|------|
| 1 | 录播 tick 的 `contract` 须与 `symbol_list.conf` 中对应 port 的 `contract` 一致 |
| 2 | `signals.conf` 每个因子的 `port`（及 `dep`）须在 `symbol_list.conf` 中存在 |
| 3 | `strategy_info.conf` 的 `signals` **键名**须与 `signals.conf` 顶层键一致 |
| 4 | `strategy_info.conf` 的 `trade_symbol` 为 **port 名**（如 `rb`），非 contract（如 `rb2610`） |
| 5 | `risk.conf` 中 `max_size` / `margin` / `close_order` 等 map 的键为 **port 名** |
| 6 | `risk.conf` 持仓灌入 map（`long_*` / `short_*`）的键为 **contract 码** |

### port 名 vs contract 码

| 概念 | 示例 | 出现位置 |
|------|------|----------|
| **port** | `rb` | `symbol_list` 顶层键；`signals.port`；`strategy.trade_symbol`；`risk.max_size` 键 |
| **contract** | `rb2610` | `symbol_list.*.contract`；录播 `market_data.contract`；`risk.long_yesterday` 等持仓 map 键 |

---

## signals.conf

JSON **对象**：顶层 **键 = 因子名**（全局唯一）。解析器：[`signal_parser_t`](../src/core/utils/signal_parser_t.cpp)。算法细节：[signal/README.md](../src/core/signal/README.md)、[algorithm/README.md](../src/core/signal/algorithm/README.md)（12 种 `var`）。

### 字段

| 字段 | 必填 | 类型 | 说明 |
|------|------|------|------|
| `port` | 是 | string | 品种 port，须在 `symbol_list.conf` 中存在 |
| `var` | 是 | string | 因子类型（见下表） |
| `len` | 否 | int | 窗口长度；缺省用算法默认值；须 ≥ 0 |
| `calc` | 否 | string | 如 `DIFF`、`TYPE` |
| `pwr` | 否 | string | 如 `LINEAR`、`SQRT`、`LOG` |
| `mode` | 否 | string | 如 `SHIFT` |
| `field` | 否 | string | 行情字段（部分 var，如 `mid`、`lastprice`） |
| `dep` | 否 | string | 依赖的 **port**（跨品种，如 `rel`） |
| `beta` | 否 | number | 回归系数（`rel` 等） |
| `std` | 否 | uint64 | 标准差参数 |
| `decay` | 否 | string/number | 衰减（`bd` 等，见 `all_vars_list.conf` 样例） |

**合法 `var`**（`signal_parser_t::is_valid`）：`bv`、`rel`、`return`、`tv`、`vi`、`wd`、`dv`、`ov`、`do`、`ts`、`bd`、`bo`。

> `name`、`type` 等字段 **仅供阅读**，解析器 **不读取**；因子名以 JSON 顶层键为准。键名 `_meta` 若出现会被当作普通因子名，**勿写入生产文件**。

### 仓库示例（[`config/signals.conf`](../config/signals.conf)）

```json
{
    "rb_bv_DIFF_LINEAR_SHIFT_1s": {
        "pwr": "LINEAR", "len": 1, "mode": "SHIFT",
        "var": "bv", "calc": "DIFF", "port": "rb"
    },
    "rb_tv_TYPE_5s": {
        "len": 5, "var": "tv", "calc": "TYPE", "port": "rb"
    }
}
```

更多 `var` 组合见 [`all_vars_list.conf`](../config/all_vars_list.conf)（TSV 格式，每行一个因子）。

---

## symbol_list.conf

JSON **对象**：顶层 **键 = port 名**（如 `rb`）。解析器：[`symbol_parser_t`](../src/core/utils/symbol_parser_t.cpp)。

### 字段

| 字段 | 必填 | 说明 |
|------|------|------|
| `contract` | 是 | 交易合约，如 `rb2610`；与录播 tick 的 `contract` 对齐 |
| `ticksize` | 是 | 最小变动价位 |
| `multiplier` | 是 | 合约乘数 |
| `commission` | 是 | 手续费率或固定费（见 `mode`） |
| `mode` | 是 | `percentage`（费率 × 名义）或 `fixed`（费率 × 成交量） |
| `symbol` | 否 | 品种代码（**解析器不读**；常与 port 相同，便于人工阅读） |
| `max_price` / `min_price` | 否 | 涨跌停；缺省 **NaN**；只在行情没给涨跌停时用：策略收到带涨跌停的行情后改用行情的，**Trade Server** 收到策略发来的 `PRC_LMT` 后也改用行情的；二者均有效时 `price_limit_rule_t` 拒掉界外价格（`EXCEED_PRICE_LIMIT`） |

**使用者**：Ss 订阅、`regression` 换算 tick/乘数、`order_ledger_t` 持仓/保证金/限价快照（`order_rules_t` 规则链消费）、`td_console` 手续费 PnL。

### 仓库示例

[`symbol_list.conf`](../config/symbol_list.conf)（单 port `rb`）与 [`symbol_list.example.conf`](../config/symbol_list.example.conf)（双 port + `_meta` 说明）。复制模板时 **删除 `_meta` 块**。

```json
{
    "rb": {
        "symbol": "rb",
        "contract": "rb2610",
        "ticksize": 1,
        "multiplier": 10,
        "commission": 0.0001,
        "mode": "percentage",
        "max_price": 4000.0,
        "min_price": 3000.0
    }
}
```

---

## strategy_info.conf

JSON **对象**：顶层 **键 = 策略名**（如 `regression.smoke`），传给 `prc.Strategy(name, ...)` 或 `RegressionFast.run(name)`。解析器：[`strategy_parser_t`](../src/core/utils/strategy_parser_t.cpp) → [`regression_t::init()`](../src/core/pricer/strategy/regression_t_initialization.cpp)。

**关联 conf**：[`signals.conf`](#signalsconf)（`signals` 键名）、[`symbol_list.conf`](#symbol_listconf)（`trade_symbol` port）、[`risk.conf`](#riskconf)（同 port 限额）。跨文件一致性见 [跨文件依赖](#跨文件依赖四类-conf)。`pricer_type` 行为与路由见 [PRICER_TYPE.md](PRICER_TYPE.md)（本文只列字段，不重复决策逻辑）。

**模板**：[`strategy_info.example.conf`](../config/strategy_info.example.conf)（含 `_meta` 注释；复制后删除 `_meta`）。`rb.1`、`rb.test`（[`strategy.conf`](../config/strategy.conf)）为 **最小 stub**，缺 `trading_hours` 等，勿作生产模板。C++ `demo_model_dumper` 默认读 `src/examples/cpp/fixtures/model_dumper/strategy_info.conf`，该文件不在仓库里，需用 `PLOUTUS_MODEL_DUMPER_STRATEGY_CONF` 另行指定。

### 带注释示例

#### `NEXT_TICK_MR`（路径 A/B 默认 smoke）

```json
{
    "regression.smoke": {
        "pricer_type": "NEXT_TICK_MR",
        "trade_symbol": "rb",
        "size": 2,
        "exec_mode": "GFD_LIMIT",
        "take": 0.8,
        "low_take": 0.4,
        "model_type": "delta",
        "big_sig_pos": 1.0,
        "big_sig_neg": -1.0,
        "big_sig_type": "fixed",
        "max_loss": 3000.0,
        "unrealized_max_loss": 1000.0,
        "freeze_seconds": 300,
        "soft_alert": 10,
        "hard_alert": 5,
        "stime": "09:00:00",
        "etime": "15:00:00",
        "trading_hours": ["09:00-10:15", "10:15-10:30", "10:30-11:15", "13:30-15:00"],
        "signals": {
            "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
            "rb_tv_TYPE_5s": 0.3
        }
    }
}
```

#### `NEXT_TICK_SWING`（波段 + trailing）

```json
{
    "regression.swing.example": {
        "pricer_type": "NEXT_TICK_SWING",
        "trade_symbol": "rb",
        "size": 1,
        "exec_mode": "GFD_LIMIT",
        "take": 0.8,
        "stop_loss": 5,
        "take_profit": 10,
        "model_type": "delta",
        "big_sig_pos": 1.0,
        "big_sig_neg": -1.0,
        "big_sig_type": "fixed",
        "max_loss": 3000.0,
        "unrealized_max_loss": 1000.0,
        "freeze_seconds": 300,
        "soft_alert": 10,
        "hard_alert": 5,
        "stime": "09:00:00",
        "etime": "15:00:00",
        "trading_hours": ["09:00-10:15", "10:15-10:30", "13:30-15:00"],
        "signals": {
            "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5,
            "rb_tv_TYPE_5s": 0.3
        }
    }
}
```

> SWING 用 **`stop_loss` / `take_profit`**（tick），**不用** `low_take`。详见 [PRICER_TYPE.md §3.5](PRICER_TYPE.md#35-next_tick_swing值-4)。

#### `group` 字段继承

子策略可只写差异字段，其余从 `group` 数组中**按顺序**的第一个命中策略继承（[`strategy_parser_t`](../src/core/utils/strategy_parser_t.cpp)）：

```json
{
    "regression.base": {
        "pricer_type": "NEXT_TICK_MR",
        "trade_symbol": "rb",
        "size": 2,
        "exec_mode": "GFD_LIMIT",
        "take": 0.8,
        "low_take": 0.4,
        "model_type": "delta",
        "big_sig_pos": 1.0,
        "big_sig_neg": -1.0,
        "big_sig_type": "fixed",
        "max_loss": 3000.0,
        "unrealized_max_loss": 1000.0,
        "freeze_seconds": 300,
        "soft_alert": 10,
        "hard_alert": 5,
        "stime": "09:00:00",
        "etime": "15:00:00",
        "trading_hours": ["09:00-10:15", "13:30-15:00"],
        "signals": { "rb_bv_DIFF_LINEAR_SHIFT_1s": 0.5 }
    },
    "regression.variant": {
        "group": ["regression.base"],
        "size": 4,
        "take": 1.0
    }
}
```

---

### 字段参考

#### 4.1 通用字段（所有 `pricer_type`）

| 字段 | 必填 | 类型 | 说明 |
|------|:----:|------|------|
| `pricer_type` | 是 | string | 策略逻辑类型；13 种取值见 [§ `pricer_type` 速查](#pricer_type-速查) 与 [PRICER_TYPE.md](PRICER_TYPE.md) |
| `trade_symbol` | 是 | string | **`symbol_list.conf` 顶层 port 名**（如 `rb`），**不是** contract（如 `rb2610`） |
| `size` | 是 | uint | 报单手数 |
| `max_loss` | 是 | number | 已实现亏损上限；配置单位为 **tick 数**，运行时 × `ticksize × multiplier × size` 得货币额 |
| `unrealized_max_loss` | 是 | number | 浮亏上限；单位同上 |
| `freeze_seconds` | 是 | uint | 触发 `max_loss` 后暂停交易秒数 |
| `soft_alert` / `hard_alert` | 是 | number | 价格告警距离（**tick 数**）；运行时 × `ticksize` |
| `stime` / `etime` | 是 | string | 交易日切窗口，如 `"09:00:00"` / `"15:00:00"` |
| `trading_hours` | 是 | string[] | 有效交易段，如 `"09:00-10:15"` |
| `exec_mode` | 是* | string | `GFD_LIMIT`、`LIMIT`、`AG_LIMIT`、`MARKET`；仅 take 系读取，见 [PRICER_TYPE.md §8](PRICER_TYPE.md#8-exec_mode-适用范围) |
| `force_flat_seconds` | 否 | uint | 各段收盘前强平提前秒数 |
| `force_flat_times` | 否 | string[] | 与上配合：从列出时刻前 `force_flat_seconds` 秒起只平不开，直到该时刻所在交易段收盘 |
| `has_max_min` | 否 | bool | 启用涨跌停逻辑；须 `symbol_list` 配 `max_price` / `min_price` |
| `max_md_delay_ms` | 否 | uint | 行情过期保护：交易时段内本地收到时间 − 交易所时间超过此值的 tick 不进交易逻辑，并按分钟打延迟统计；不配或 0 为关闭 |
| `group` | 否 | string[] | 缺字段时从组内策略名**顺序**继承 |

#### 4.2 因子与信号（`use_signal=true` 时）

| 字段 | 必填 | 类型 | 说明 |
|------|:----:|------|------|
| `signals` | 是 | map | **`signals.conf` 顶层键 → 回归系数**；init 时对每个键发 `SUB_SIG` |
| `model_type` | 是 | string | 如 `delta`（差分合成） |
| `signal_time` | 否 | string | 默认 `"exchange"`；非 exchange 时用本地时间戳 |

`DAILY_PLAIN`、`INTRADAY_VOLUME` **不**订阅 Signal Server，**不需要** `signals` / `model_type`。

#### 4.3 Take 系阈值（`NEXT_TICK_MR` / `NEXT_TICK_MR_BIG_SIG` / `SAME_TICK_TAKER` / `EARLY_NEXT_TICK_MR`）

| 字段 | 必填 | 类型 | 说明 |
|------|:----:|------|------|
| `take` | 是 | number | 建仓阈值（tick） |
| `low_take` | 是 | number | 平仓 / flatten 阈值（tick） |
| `late_exec` | 否 | uint | 纳秒延迟；默认 **450**（`EARLY_NEXT_TICK_MR` 延迟线程用） |

`SAME_TICK_PATS` **不**走 `init_take_param`，**不需要** `take` / `low_take`。

#### 4.4 大信号 bigsig（`use_bigsig=true` 时）

| 字段 | 必填 | 类型 | 说明 |
|------|:----:|------|------|
| `big_sig_pos` / `big_sig_neg` | 是 | number | `fixed`：绝对阈值；`max_open`：样本极值乘数（取 abs） |
| `big_sig_type` | 是 | string | `fixed` 或 `max_open` |
| `signal_sample_size` | 是* | uint | `big_sig_type=max_open` 时开盘样本 tick 数 |
| `big_sig_valid_check` | 否 | uint | 连续有效 tick 数；**0** 表示不校验 |

Bar / TOP / losswin 系、`DAILY_PLAIN`、`INTRADAY_VOLUME` **无** bigsig。

#### 4.5 `NEXT_TICK_SWING`

| 字段 | 必填 | 类型 | 说明 |
|------|:----:|------|------|
| `take` | 是 | number | 入场信号阈值 |
| `stop_loss` | 是 | number | 止损（tick） |
| `take_profit` | 是 | number | 止盈（tick） |

#### 4.6 `BAR_TOP`

| 字段 | 必填 | 类型 | 说明 |
|------|:----:|------|------|
| `bar_size` | 是 | uint | 时间 bar 长度（秒） |
| `take` | 是 | number | 信号阈值 |
| `hl_ratio` | 是 | number | 高低点相对 bar 位置 |
| `stop_loss` / `take_profit` | 是 | number | bracket（tick） |
| `top_size` | 是 | uint | top 信号个数 |

另需 §4.2 因子字段。逻辑见 [PRICER_TYPE.md §5](PRICER_TYPE.md#5-bar_top值-7)。

#### 4.7 `BAR_INTERVAL` / `NEXT_TICK_TOP`

| 字段 | 必填 | 类型 | 说明 |
|------|:----:|------|------|
| `take` | 是 | number | 信号阈值 |
| `adjust` | 是 | number[] | bracket 价格调整系数（见 losswin） |
| `stop_loss` / `take_profit` | 是 | number | bracket（tick） |
| `top_size` | 是 | uint | top 信号个数 |
| `flat_time` | 是 | string | 日末强平时刻，如 `"14:59:55"` |
| `checkpoints` | 是* | string[] | `BAR_INTERVAL`：wall-clock checkpoint 列表 |
| `sample_stime` / `sample_etime` | 是* | string | `NEXT_TICK_TOP`：采样窗起止 |
| `standardized` | 否 | string | `"true"` / `"false"`；`BAR_INTERVAL` 是否标准化 top |
| `trade_logic` | 否 | string | `NEXT_TICK_TOP`：`top` / `std` / `sum` 组合 |
| `pos_thresh` / `neg_thresh` | 否 | number | 默认 **0.0001** / **-0.0001** |
| `check_points_flatten` | 否 | string[] | 与 `volume_reverse_ratio` 配合的 flatten checkpoint |
| `volume_reverse_ratio` | 否* | number | 配 `check_points_flatten` 时使用 |
| `px_move` | 否 | string | `"true"` 启用价格移动逻辑 |

> `NEXT_TICK_TOP` 配置串以 `NEXT_TICK_TOP` 为前缀即可匹配（如 `NEXT_TICK_TOP_STD`）。

#### 4.8 `VOLUME_REVERSE`

| 字段 | 必填 | 类型 | 说明 |
|------|:----:|------|------|
| `mean_take` / `px_take` / `std_take` | 是 | number | 多因子 take 阈值 |
| `adjust` | 是 | number[] | bracket 调整 |
| `stop_loss` / `take_profit` | 是 | number | bracket（tick） |
| `base_volume_time` | 是 | string | 基准量采样时刻 |
| `volume_thresh` | 是 | number | 相对基准量的放量倍数 |
| `checkpoints` | 是 | string[] | checkpoint 时间列表 |
| `flat_time` | 是 | string | 日末强平 |
| `trade_logic` | 是 | string | `mean` / `px` / `std` 组合 |
| `one_reverse` | 是 | string | `"true"` / `"false"`；每 checkpoint 是否只允许一次反转 |

#### 4.9 `VOLUME_BAR`

| 字段 | 必填 | 类型 | 说明 |
|------|:----:|------|------|
| `mean_take` / `px_take` / `top_take` / `topstd_take` | 是 | number | 多因子 take |
| `adjust` | 是 | number[] | bracket 调整 |
| `stop_loss` / `take_profit` | 是 | number | bracket（tick） |
| `max_trades` | 是 | uint | 单日最大成交次数 |
| `volume_thresh` | 是 | number | 成交量 bar 阈值 |
| `flat_time` | 是 | string | 日末强平 |
| `trade_logic` | 是 | string | `mean` / `px` / `std` / `top` 组合 |
| `night_volume` | 否 | uint | 夜盘累计量初值 |

#### 4.10 `INTRADAY_VOLUME`

| 字段 | 必填 | 类型 | 说明 |
|------|:----:|------|------|
| `volume_thresholds` | 是 | map | **5 个** checkpoint 时刻 → 放量倍数；键须与 `checkpoints` 逐个相同。某个键对不上时，该检查点的倍数按 0 处理（等于不看放量），启动时不报错 |
| `checkpoints` | 是 | string[] | **5 个**时刻。第 1 个只是第一段的起点，它在 `volume_thresholds` 里的倍数用不到；后 4 个各结束一段并做一次判断 |
| `stops_sizes` | 是 | map | 止损 tick → 手数；**1–5** 档，每档一张开仓单、各自止损。止盈固定 10000 tick（截到涨跌停价挂着），等于不止盈 |
| `terminate` | 是 | uint | 到 `flat_time` 后分几个 tick 平完：前 N−1 个 tick 把仓位大致均分着平（IOC，挂对手价），最后一个 tick 把剩余全部按对手价 ±2 tick 的 IOC 平掉；IOC 没成交的部分加回待平量，下个 tick 再平。填 1 就是一次全平 |
| `flat_time` | 是 | string | 收盘前停止：撤掉未成交的开仓单和止盈单，按 `terminate` 平仓，然后策略停止（当天不再交易） |
| `open_volume` / `base_volume` | 否 | uint | 开盘 / 基准量初值 |
| `open_volume_time` | 否 | string | 默认 `"09:00:00"`；此后第一个 tick 的累计成交量记为 open_volume |
| `base_volume_time` | 否 | string | 默认 `"09:30:00"`；`open_volume_time` 到此时刻的成交量就是基准量 |

**不需要** `signals`。逻辑见 [PRICER_TYPE.md §6.3](PRICER_TYPE.md#63-intraday_volume值-12)。通用字段里的 `size` 在这个模式不决定手数（手数看 `stops_sizes`），只用来换算 `max_loss` / `unrealized_max_loss`，建议填各档手数之和。

配置时注意：

- **一次运行只管一个时段。** 到 `flat_time` 停止只比较一天里的时刻：日盘写 `flat_time = "14:55:00"`，如果 `trading_hours` 里也有夜盘，21:00 的行情一来就算"已过 14:55"，策略直接停止，第二天日盘也不交易。所以要么只写日盘时段，要么所有时刻（`open_volume_time`、`base_volume_time`、`checkpoints`、`flat_time`）都按夜盘写。
- **不要只配 `force_flat_seconds` 不配 `force_flat_times`。** 那样每段交易时间的收盘（如 10:15、11:30）前都会进入 CLOSE_TIME，这个模式遇到 CLOSE_TIME 就平仓停止，10:15 之前就停了。收盘平仓交给 `flat_time` 即可。
- **进程要在 `open_volume_time` 之前启动。** 第一笔 tick 比 `open_volume_time` 晚 60 秒以上就算开盘后才启动，这时 open_volume 取的是启动时的累计量，基准量量不全：配了 `base_volume` 就用配置值；没配就打 ERROR（`started after open_volume_time ... no trading this session`），本时段不开仓。取完基准量发现是 0 时也一样不开仓。
- **每天最多开一次仓。** 某个检查点条件满足就按各档开仓，当天不再开新仓。开仓单是被动挂单：开多挂买一价、开空挂卖一价，行情直接跑走时可能不成交，到 `flat_time` 撤掉。
- 用日盘配置时，进程不要跨夜盘运行：夜盘的每个 tick 都在 `stime`～`etime` 之外，会各打一条 WARN。
- **账户风控里这个合约的 `close_order` 要配 3（平今优先）。** 这个模式当天开仓、当天止损或收盘平仓，平的都是今仓。配 2（有昨仓才平昨）或缺省 0 时，Ts 把止损和收盘的卖单（买单）落成反向开仓，账户留下多空锁仓：一天一次 2 手的交易收盘后是多 2 手、空 2 手，手续费和保证金都多一份。仓库里的 [`config/risk.conf`](../config/risk.conf) 已给 rb 配 3；多账户时每个账户的风控文件要各自改。见 [`close_order` 取值](#close_order-取值)。

示例：[`config/strategy_info.conf`](../config/strategy_info.conf) 里的 `rb.intraday_volume`（rb 日盘，基准量取 09:00～09:30，之后每 30 分钟交易时间判断一次，倍数 1.0 只是起步值，未经回测）。可以用 `PLOUTUS_STRATEGY=rb.intraday_volume` 跑 `demo_historical_tick_replay` 回放一天 tick，看开仓、止损、收盘平仓的委托和回报。

#### 4.11 `DAILY_PLAIN`

| 字段 | 必填 | 类型 | 说明 |
|------|:----:|------|------|
| `ma5` / `ma_ratio` / `mr_ratio` | 是 | number | 均线与动量 score 分量 |
| `volume_prev1` / `volume_prev2` / `volume_ratio` | 是 | number | 量能 score 分量 |
| `take` / `low_take` | 是 | number | 开平仓 score 阈值 |
| `capital` | 是 | number |  sizing 资金基准 |
| `stop_loss` | 是 | number | 持仓止损（tick）；`pos=0` 时被忽略 |
| `px_enter` | 是 | number | 入场参考价 |
| `pos` | 是 | int | 目标方向 / 手数符号 |
| `fund_bias` | 是 | int | 资金偏置 |

**不需要** `signals`；执行时刻固定 **14:59:55**。

---

### `pricer_type` 速查

除 §4.1 通用字段外，各类型**额外必填**摘要（行为细节 → [PRICER_TYPE.md](PRICER_TYPE.md)）：

| `pricer_type` | 因子 | bigsig | 额外必填字段 |
|---------------|:----:|:------:|--------------|
| `NEXT_TICK_MR` | ✓ | ✓ | §4.2 + §4.3 + `exec_mode` |
| `NEXT_TICK_MR_BIG_SIG` | ✓ | ✓ | 同 MR |
| `EARLY_NEXT_TICK_MR` | ✓ | ✓ | 同 MR（`exec_mode` 运行时忽略） |
| `SAME_TICK_TAKER` | ✓ | ✓ | 同 MR |
| `SAME_TICK_PATS` | ✓ | ✓ | §4.2 + §4.4（**无** take/low_take） |
| `NEXT_TICK_SWING` | ✓ | ✓ | §4.2 + §4.4 + §4.5 |
| `NEXT_TICK_TOP`（前缀匹配） | ✓ | ✗ | §4.2 + §4.7（含 sample 窗） |
| `BAR_TOP` | ✓ | ✗ | §4.2 + §4.6 |
| `BAR_INTERVAL` | ✓ | ✗ | §4.2 + §4.7（含 checkpoints） |
| `VOLUME_REVERSE` | ✓ | ✗ | §4.2 + §4.8 |
| `VOLUME_BAR` | ✓ | ✗ | §4.2 + §4.9 |
| `INTRADAY_VOLUME` | ✗ | ✗ | §4.10 |
| `DAILY_PLAIN` | ✗ | ✗ | §4.11 |

---

### 关键概念

| 概念 | 说明 |
|------|------|
| **trade_symbol vs contract** | `trade_symbol` 是 port（`rb`）；实际合约、乘数、tick 来自 `symbol_list.conf` |
| **signals 映射** | 键 = `signals.conf` 因子名，值 = 回归系数；Ss 推送 `PUB_SIG` 后加权合成 |
| **exec_mode** | 仅 take 系在 `take_trading_logic` 中影响限价 / 市价 / GFD；见 [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) |
| **max_loss 单位** | 配置为 tick 数；`init_risk` 换算为货币：`× ticksize × multiplier × size` |
| **group 继承** | 子策略缺字段时按 `group` 数组顺序在其它策略块中查找；找不到则 assert / 返回 NaN |

---

### 自检清单

上线或回测前逐项核对：

1. 策略名与 Python `prc.Strategy("…")` / `RegressionFast.run("…")` 一致。
2. `trade_symbol` 存在于 `symbol_list.conf`，且录播 tick 的 `contract` 与该 port 的 `contract` 一致。
3. `signals` 每个键存在于 `signals.conf`，且因子 `port` / `dep` 在 symbol 表中有定义。
4. `pricer_type` 与所需子字段匹配（尤其 SWING 用 `stop_loss` 而非 `low_take`）。
5. `big_sig_type=max_open` 时已填 `signal_sample_size`。
6. `has_max_min=true` 时 symbol 已配 `max_price` / `min_price`。
7. Bar / volume 类的 `checkpoints` 数量与 `volume_thresholds`（`INTRADAY_VOLUME`）一致。
8. `risk.conf` 中同 port 的 `max_size` / `margin` 与 `size` 不冲突。
9. 使用 `group` 时，被引用策略块已定义且字段完整。
10. 生产 JSON **无** `_meta` 块（解析器会把 `_meta` 当普通策略名）。

---

## risk.conf

JSON **对象**；由 [`risk_config_t::parse`](../src/core/trade/risk/risk_config_t.cpp) 解析成 `risk_config_t`，按值交给 Ts 的账本、规则链和账户关卡，它们不读全局配置。

- `trade_server_t::new_trade_server(td)`：用全局配置的 `risk`（本文件）和 `symbol`。
- `trade_server_t::new_trade_server_with_config(td, source)`：用调用方给的来源。一个进程跑多个账户时每个 Ts 一份，如 `[path] { return risk_config_t::from_file(path); }`（`symbol` 仍用全局配置；文件读不了时打 ERROR、返回空配置）。

### 字段

| 字段 | 必填 | 类型 | 说明 |
|------|------|------|------|
| `total_margin` | 是 | number | 账户总保证金（`remain_margin` 初值）。**>0** 时 conf 为准，`CUSCAP_STS` 不覆盖；**=0** 时由柜台 `availablecapital` 赋值 |
| `default_max_size` | 否 | int | 单合约默认最大持仓；缺省 **0** |
| `default_max_net_size` | 否 | int | 默认最大净持仓；缺省 **0** |
| `max_size` | 否 | map | **port → 最大持仓**（经 `symbol_parser` 转 contract） |
| `max_net_size` | 否 | map | **port → 最大净持仓** |
| `margin` | 否 | map | **port → 保证金率** |
| `close_order` | 否 | map | **port → 平仓顺序类型**（见下表） |
| `capital_check_seconds` | 否 | int | 盘中定时查资金、与柜台对账的间隔（秒）；缺省 **0** 不查。实盘建议 30–60，太短会撞柜台查询流控。见 [TRADE_SERVER.md § 盘中定时查资金对账](TRADE_SERVER.md#盘中定时查资金对账) |
| `capital_check_tolerance` | 否 | number | 对账容差（相对值）；缺省 **0.05** |
| `position_check_seconds` | 否 | int | 盘中定时查持仓、与 Ts 账本比多头 / 空头手数的间隔（秒）；缺省 **0** 不查。连续两次对不上报告警 `position_mismatch`。第一次多等半个间隔，和资金查询错开。见 [TRADE_SERVER.md § 盘中定时查持仓对账](TRADE_SERVER.md#盘中定时查持仓对账) |
| `default_max_orders` | 否 | int | 每个合约本交易日 Ts 报单笔数上限（反手拆单每段算一笔）；缺省 **0** 不限。超了拒 `EXCEED_ORDER_LIMIT` |
| `max_orders` | 否 | map | **port → 报单笔数上限**，覆盖 `default_max_orders` |
| `default_max_cancels` | 否 | int | 每个合约本交易日 Ts 撤单笔数上限；缺省 **0** 不限。到了上限拒新单 `EXCEED_CANCEL_LIMIT`，撤单本身不拦 |
| `max_cancels` | 否 | map | **port → 撤单笔数上限**，覆盖 `default_max_cancels` |
| `max_daily_loss` | 否 | number | 当日亏损熔断额（元，正数）；缺省 **0** 不查。按资金回报算「平仓盈亏 + 持仓盈亏 − 手续费」，亏损达到它时停止交易（只接受纯平仓）。要同时配 `capital_check_seconds`，目前只有 CTP 报盈亏 |
| `long_yesterday` / `long_today` | 否 | map | **contract → 多头持仓**（启动灌入，≥ 0） |
| `short_yesterday` / `short_today` | 否 | map | **contract → 空头持仓**（≤ 0） |

### `close_order` 取值

策略下开仓单（`OPEN`）、手上有反向持仓时，按这个值决定是否先平。「保证金不够」指按整笔开仓估的保证金超过预算。

| 值 | 保证金不够 | 保证金够 |
|----|------------|----------|
| `0` | 先平昨、再平今 | 整笔开仓（锁仓） |
| `1` | 先平今、再平昨 | 整笔开仓（锁仓） |
| `2` | 先平昨、再平今 | 本合约今天还没开过仓才平昨（上期所等常用） |
| `3` | 先平今、再平昨 | 平今 |
| `10` | 不改方向 | 不改方向 |

2 的用意是本合约今天开过仓后不再平今、改为锁仓，适合隔夜持仓、平今手续费高的品种；当天开仓当天平仓的策略（日内止损、收盘平仓）要用 3，否则卖单（买单）会落成反向开仓，留下锁仓。

反向持仓平不完整笔时，Ts 把单拆成平仓段和开仓段（反手拆单），策略仍只看到一笔单；`max_size` 和保证金只按开仓段算。拆法、回报和撤单见 [TRADE_SERVER.md § 开平方向与反手拆单](TRADE_SERVER.md#开平方向与反手拆单)。

> 缺 `default_max_*` 或未出现在 `max_size` map 中的 port → **max_size=0 → 拒单**（`EXCEED_MAX_POS`）。回测 PnL=0 常见原因之一。详见 [`risk.example.conf`](../config/risk.example.conf) 的 `_meta.note_*`。

> 报单 / 撤单笔数和亏损熔断见 [TRADE_SERVER.md § 账户级关卡](TRADE_SERVER.md#账户级关卡)。笔数按订单流水在重启后接着算；上限按交易所报撤单监管阈值留余量配。

> 运行中重载（`trade_server_t::reload_config`）时，`max_size` / `max_net_size` / `close_order` / `margin` 都按当前 `risk.conf` 整表重建：改了的值立即生效，**删掉的条目回到默认值**，结果与用同一份文件重启一致。加载和重载后都会打 `[order_ledger][limit]` 日志列出每个合约生效的限额，删条目导致值变化时打 WARN，见 [TRADE_SERVER.md](TRADE_SERVER.md#保证金与手续费日志)。

### 仓库示例（[`config/risk.conf`](../config/risk.conf)）

```json
{
    "total_margin": 600000,
    "default_max_size": 50,
    "default_max_net_size": 50,
    "max_size": { "rb": 20 },
    "close_order": { "rb": 3 },
    "margin": { "rb": 0.1 }
}
```

---

## ctp_config.json

**柜台账号文件**（含密码）：放本地 `config/ctp_config.json`，**权限必须是 600**（组或其他用户有任何权限时 C++ 和 Python 都拒绝读取），被 [`.gitignore`](../.gitignore) 忽略，不进 git。不经 `conf.add`。读它的有两处：

| 读取方 | 文件位置 | 没有文件时 |
|--------|----------|------------|
| C++ CTP demo（[`demo_ctp_config.hpp`](../src/examples/cpp/demo_ctp_config.hpp)） | 环境变量 `PLOUTUS_CTP_CONFIG`（`demo_ctp_live` 固定读 `/shared/ctp_config.json`） | `PLOUTUS_CTP_MD_*` / `PLOUTUS_CTP_TD_*` 环境变量 |
| Python 柜台脚本（[`ploutus.accounts`](../src/python/scripts/accounts.py)：示例脚本、`tool.get_td/get_md`） | `PLOUTUS_CTP_CONFIG`；没设时从当前目录、再从 `ploutus` 包所在目录逐级往上找 `config/ctp_config.json` | `PLOUTUS_ACCOUNT_<名字>_<字段>` 环境变量 |

C++ demo 可选覆盖 exchange 键名：`PLOUTUS_CTP_MD_KEY`、`PLOUTUS_CTP_TD_KEY`。

### 顶层结构

| 键 | 必填 | 说明 |
|----|------|------|
| `name` | 否 | 描述（仅阅读） |
| `exchanges` | 是 | 按名字放各个账号 |
| `run` | 推荐 | C++ demo 默认用的 Md/Td 账号名 |

### `exchanges.<name>`

| 字段 | Md | Td | 说明 |
|------|:--:|:--:|------|
| `type` | 是 | 是 | `ctp` / `ustp` / `rem` / `xtp` 等，对应 `mkt.Md` / `mkt.Td` 的同名类型（C++ demo 只收 `ctp`） |
| `ip` | 是 | 是 | Front 地址，如 `tcp://182.254.243.31:30011` |
| `broker` | 是 | 是 | 经纪商代码（XTP 行情填 client id） |
| `user` | 是 | 是 | 登录名 |
| `password` | 是 | 是 | 登录密码 |
| `appid` | 否 | 是* | 穿透式监管 appid（SimNow：`simnow_client_test`） |
| `authcode` | 否 | 是* | 穿透式 authcode |
| `flow_path` | 否 | 否 | C++ CTP 交易流文件目录（私有流断点续传位置）；不写 = `ctp_flow/td_<broker>_<user>/`（相对当前目录），每个账户一个，不存在就建 |
| `location` / `product` / `auth` / `investor` | 否 | 否 | 非 CTP 柜台的附加参数，原样传给 `mkt.Md` / `mkt.Td`（Md 只用 `location`） |

### 账号命名（Python）

行情账号叫 `md_<名字>`，交易账号叫 `td_<名字>`：`accounts.md("md_ctp")`、`accounts.td("td_ctp")`；`tool.get_td("CTP")` 读 `td_CTP`、`tool.get_md("CTP")` 读 `md_CTP`。名字区分大小写。示例脚本用到的名字见各脚本里的 `accounts.md/td(...)` 调用。

环境变量 `PLOUTUS_ACCOUNT_<名字>_<字段>` 覆盖文件里的同名字段（名字保持大小写、非字母数字换成下划线，字段大写），如 `PLOUTUS_ACCOUNT_td_ctp_PASSWORD`；没有账号文件时也可以全部用环境变量给（至少 `TYPE`、`IP`、`USER`、`PASSWORD`）。

### `run` 段（C++ demo）

| 字段 | 说明 |
|------|------|
| `md_exchange` | `exchanges` 中的 Md 键名（默认回退 `md_ctp`） |
| `td_exchange` | `exchanges` 中的 Td 键名（默认回退 `td_ctp`）；有 `accounts` 时不用 |
| `accounts` | 多个交易账户，见下节；没有时只有 `td_exchange` 一个账户 |

### 多个交易账户（C++ `demo_ctp_live`）

`run.accounts` 每项一个账户，模板见 [`ctp_config.multi.example.json`](../config/ctp_config.multi.example.json)：

| 字段 | 必填 | 说明 |
|------|:----:|------|
| `td_exchange` | 是 | `exchanges` 里这个账户的 Td 条目名 |
| `strategies` | 多账户时是 | 这个账户跑的策略（`strategy_info.conf` 里的名字）；策略只往本账户下单 |
| `risk_conf` | 多账户时是 | 这个账户的风控文件（格式同 `risk.conf`，含限额和启动持仓）；相对路径相对配置目录（`demo_ctp_live` 为 `/shared/`） |

- 每个账户一套 Td + Ts + 订单流水（`journal/orders_<账户>_<交易日>.log`，交易日取 CTP 登录给的，夜盘属于下一个交易日），行情 Md 和信号 Ss 共用。
- 启动时拒绝：同一 Td 条目写两次、两个条目是同一经纪商 + 账户、两个账户 `flow_path` 相同、两个账户共用一份风控文件、同一策略写在两个账户下；不止一个账户时缺 `strategies` 或 `risk_conf`。报错只带条目名，不带账户号。
- 同一套策略参数要跑两个账户：在 `strategy_info.conf` 里复制一份换个名字。
- 自成交检查和账户级风控都按账户算，不跨账户合并。
- 设了 `PLOUTUS_CTP_TD_KEY` 时只用它指的那一个账户（忽略 `accounts`）；`demo_ctp_live` 启动时清掉这个变量。

### 使用方式

```bash
cp config/ctp_config.example.json config/ctp_config.json   # 填入 SimNow/券商参数
chmod 600 config/ctp_config.json
export PLOUTUS_CTP_CONFIG=$PWD/config/ctp_config.json     # C++ demo 需要；Python 不设也能找到
./build/ploutus/demo_ctp_live    # 或 demo_zmqsvr_ctp、demo_amqsvr_ctp
```

[`scripts/generate_live_configs.py`](../scripts/generate_live_configs.py) 交互生成时密码不回显、打印时遮掉，写出的 `ctp_config.json` 权限为 600。

### 从旧仓库迁移账号

以前写在仓库里的账号（旧 `config/ctp_config.json`、`config/ploutus.json`，以及示例脚本和 `tool.py` 里写死的账号）已从仓库删除。拉取前先备份本地 `config/ctp_config.json`、`ploutus.json`、`template.json`（拉取会删掉这几个被跟踪的文件；本地改过时 git 会拒绝拉取）。拉取后在仓库根目录运行：

```bash
python3 scripts/migrate_accounts.py      # python2 也可
```

它从删除这些文件之前的提交里读出全部账号，按上面的命名写进 `config/ctp_config.json`（权限 600；文件已存在时只补没有的账号，已有的不动），只打印账号名。旧 `ploutus.json` 里的 `md_ctp` 改名为 `md_ctp_zmq`（`zmqsvr.py` 用），`td_ctp1` 保留原名。**旧密码在 git 历史和远端仓库里仍能看到，迁移后必须到柜台改密码，再改本地账号文件。**

---

## ploutus.json 与 template.json

历史 ploutus 运行时配置（exchanges / pricers / dbs / run），含真实账号，已从仓库删除并加入 `.gitignore`。仓库内代码不读这两个文件；其中的账号由 [`scripts/migrate_accounts.py`](../scripts/migrate_accounts.py) 迁到 `ctp_config.json`。新建账号文件请复制 [`ctp_config.example.json`](../config/ctp_config.example.json)。

---

## all_vars_list.conf

**TSV**（制表符分隔）：`因子名\t{JSON}`。供 [`test_conf.py`](../src/examples/python/tools/test_conf.py) 演示：

```python
conf.add("vars", ploutus_env.config_path("all_vars_list.conf"))
conf.dump("vars", ploutus_env.config_path("new.conf"))  # 导出合并结果
```

每行 JSON 与 `signals.conf` 单条结构相同，覆盖 `bd`、`rel`、`return`、`delta`、`avg`、`raw` 等扩展样例（部分 `var` 不在 `signal_parser_t::is_valid` 十二种内，仅作配置演示）。**与四类 conf 无交叉引用要求**。

---

## instrs.txt

纯文本，**一行一个合约码**（如 `ag2607`）。中间件 Md 客户端直接读取，**不经** conf 解析器：

| 消费者 | 用法 |
|--------|------|
| [`zmqmd.py`](../src/examples/python/live/zmqmd.py) | ZMQ 行情订阅列表 |
| [`amqmd.py`](../src/examples/python/live/amqmd.py) | AMQP 行情订阅 |
| [`rem.py`](../src/examples/python/adapters/rem.py)、[`xtp.py`](../src/examples/python/adapters/xtp.py) 等 | 各柜台 Md 示例 |
| C++ `demo_zmqmd` 等 | `PLOUTUS_INSTRS_FILE` 或默认 `PLOUTUS_CONFIG_DIR/instrs.txt` |

与 `symbol_list.conf` 的 **`contract`** 应对同一套标的，但文件格式与加载路径独立。

---

## 对齐检查清单

上线或换录播数据前：

| # | 检查项 |
|---|--------|
| 1 | tick `contract` == `symbol_list` 各 port 的 `contract` |
| 2 | `strategy_info.signals` 每个键 ∈ `signals.conf` |
| 3 | `signals.conf` 各因子 `port`（及 `dep`）∈ `symbol_list` |
| 4 | `strategy_info.trade_symbol` ∈ `symbol_list` |
| 5 | tick 时间戳 ∈ `trading_hours` |
| 6 | `risk.conf` 对 trade port 配置了合理 `max_size` / `max_net_size` |
| 7 | CTP 实盘：账号文件中 Md/Td front 与账号有效，权限 600，且 **未提交** 进 git |

---

## 使用场景速查

| 场景 | 需加载的配置 | 代表脚本 |
|------|--------------|----------|
| 回放 + Ts + Ss + Strategy | 四类 conf | `run_factor_replay.py`、`trade_server.py` |
| 录 market_update + 路径 B 回测 | 四类 conf | `dump_market_update.py`、`run_factor_backtest.py` |
| Ts 骨架（仿真 Td + 回放） | 四类 conf（`strategy.conf`） | `trade_server.py` |
| 仅 tick 落盘 | 通常不需要 conf | `replay.py` |
| 仅 Ss 因子 dump | signal + symbol | 可只加载前两份 |
| CTP 上游 + ZMQ/AMQP | `PLOUTUS_CTP_CONFIG` + `instrs.txt` | `demo_zmqsvr_ctp`、`zmqmd.py` |
| conf 合并演示 | `all_vars_list.conf` | `test_conf.py` |

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **config 目录索引** | [config/README.md](../config/README.md) |
| **回测中的 conf 对齐** | [BACKTEST.md](BACKTEST.md) |
| **Signal Server** | [signal/README.md](../src/core/signal/README.md) |
| **12 种 `var` 算法** | [algorithm/README.md](../src/core/signal/algorithm/README.md) |
| **策略执行** | [pricer/strategy/README.md](../src/core/pricer/strategy/README.md) |
| **Trade Server 风控** | [TRADE_SERVER.md](TRADE_SERVER.md) |
| **CTP demo 与环境变量** | [src/examples/cpp/README.md](../src/examples/cpp/README.md) |
| **学习路径 Phase 5** | [LEARNING.md](LEARNING.md) |
| **示例脚本索引** | [src/examples/README.md](../src/examples/README.md) |
| **文档总索引** | [docs/README.md](README.md) |
