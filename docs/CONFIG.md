# 配置文件说明（CONFIG）

> **本文件是 ploutus 运行时配置的权威说明**：四类 JSON conf（`signals` / `symbol` / `strategy` / `risk`）、CTP 连接 JSON、辅助模板与 fixtures。回测上下文与对齐清单见 [BACKTEST.md](BACKTEST.md) §7。

示例与默认配置目录：**[`config/`](../config/)**（2026-06 自 `src/examples/python/` 迁出）。Python 通过 `ploutus_env.config_path(...)` 解析路径；C++ demo 通过 `PLOUTUS_CONFIG_DIR` 或 `demo_common.hpp` 相对路径解析。

---

## config 目录总览

本表仅列 **可提交 Git 的模板**（`*.example.*` 及 JSON 参考模板）。复制改名后填入本地值即可生成运行时 conf；**生产 JSON 须删除 `_meta` 块**。运行时文件（`signals.conf`、`ctp_config.json`、`instrs.txt`、`fixtures/` 等）的加载方式见 [路径解析与加载方式](#路径解析与加载方式)，字段说明见下文各专章。

| 模板文件 | 复制为 | 用途 |
|----------|--------|------|
| [`signals.example.conf`](../config/signals.example.conf) | `signals.conf` | Signal Server 因子定义（`_meta` 注释全字段） |
| [`symbol_list.example.conf`](../config/symbol_list.example.conf) | `symbol_list.conf` | port → 合约/乘数/手续费 |
| [`strategy_info.example.conf`](../config/strategy_info.example.conf) | `strategy_info.conf` | 完整策略参数（回测/联调首选） |
| [`strategy.example.conf`](../config/strategy.example.conf) | `strategy.conf` | 最小 Ts 骨架 stub（`rb.1`） |
| [`risk.example.conf`](../config/risk.example.conf) | `risk.conf` | Trade Server 风控与保证金 |
| [`ctp_config.example.json`](../config/ctp_config.example.json) | 任意路径（如 `ctp_config.json`） | CTP Md/Td 连接占位符；经 `PLOUTUS_CTP_CONFIG` 加载 |
| [`instrs.example.txt`](../config/instrs.example.txt) | `instrs.txt` | 中间件 Md 订阅合约列表（每行一个合约代码） |
| [`ploutus.json`](../config/ploutus.json) | — | 旧版 ploutus 运行时 JSON **参考模板**（exchanges/pricers/dbs/run；不经 `conf.add`） |
| [`template.json`](../config/template.json) | — | 更完整的 ploutus 运行时 JSON **参考模板**（含 LTS/AMQ、`run.instruments_file`） |

```bash
cp config/signals.example.conf config/signals.conf
cp config/symbol_list.example.conf config/symbol_list.conf
cp config/strategy_info.example.conf config/strategy_info.conf
cp config/risk.example.conf config/risk.conf
cp config/instrs.example.txt config/instrs.txt
cp config/ctp_config.example.json /path/to/my_ctp.json   # export PLOUTUS_CTP_CONFIG=...
```

### 模板 vs 运行时配置

| 模式 | 文件 | 建议 |
|------|------|------|
| **可提交 Git 的模板** | `*.example.conf`、`*.example.json` | 保留占位符（`YOUR_*`）；`_meta` 块仅供阅读，**生产 JSON 须删除** |
| **本地运行时** | `signals.conf`、`symbol_list.conf`、`strategy_info.conf`、`risk.conf`、`ctp_config.json`、`ploutus.json`、`template.json` | 含真实合约/限额/凭证；根 [`.gitignore`](../.gitignore) **已忽略** `ctp_config.json` / `ploutus.json` / `template.json` |
| **演示 stub** | `strategy.conf` 内 `rb.1` / `rb.test` | 缺 `trading_hours` 等字段，**勿作生产模板** |

### `.gitignore`（凭证 JSON）

根目录 [`.gitignore`](../.gitignore) 已忽略下列本地运行时副本（模板 [`ctp_config.example.json`](../config/ctp_config.example.json) 仍跟踪）：

```gitignore
/config/ctp_config.json
/config/ploutus.json
/config/template.json
```

若历史上已提交含真实 `user`/`password` 的文件，须 `git rm --cached` 后轮换口令；`risk.conf` / `symbol_list.conf` 等可按需自行追加忽略规则。

---

## 路径解析与加载方式

### Python：`ploutus_env.config_path`

[`ploutus_env.config_path()`](../src/examples/python/ploutus_env.py) 将文件名拼到配置目录：

```python
import ploutus_env
ploutus_env.setup()
from ploutus import conf

# 推荐：指向仓库 config/
export PLOUTUS_CONFIG_DIR=config   # 或绝对路径

conf.add("signal", ploutus_env.config_path("signals.conf"))
conf.add("symbol", ploutus_env.config_path("symbol_list.conf"))
conf.add("strategy", ploutus_env.config_path("strategy_info.conf"))  # 或 strategy.conf
conf.add("risk", ploutus_env.config_path("risk.conf"))
```

| 环境变量 | 默认 | 说明 |
|----------|------|------|
| `PLOUTUS_CONFIG_DIR` | `src/examples/python/`（相对示例脚本目录） | **推荐设为 `config` 或绝对路径**；勿指向 `build/ploutus` |
| `PLOUTUS_CTP_CONFIG` | — | CTP JSON 路径（见 [ctp_config.json](#ctp_configjson)）；不经 `conf.add` |

C++ demo 默认 `PLOUTUS_CONFIG_DIR=src/examples/python`；使用 [`config/`](../config/) 时须 `export PLOUTUS_CONFIG_DIR=config`（见 [`demo_common.hpp`](../src/examples/cpp/demo_common.hpp)）。

### `conf.add` 注册名与解析器

| `conf.add` 名 | 典型文件 | 解析器 | 消费者 |
|---------------|----------|--------|--------|
| `signal` | `signals.conf` | `signal_parser_t` | Signal Server（`signal_server_t`） |
| `symbol` | `symbol_list.conf` | `symbol_parser_t` | Ss、regression、`position_manage_t` |
| `strategy` | `strategy_info.conf` / `strategy.conf` | `strategy_parser_t` | `regression_t::init()`、`prc.Strategy` |
| `risk` | `risk.conf` | `risk_parser_t` | `position_manage_t`（Trade Server 风控） |
| `vars` | `all_vars_list.conf` | 通用 `conf_t` | 仅 `test_conf.py` 演示 `conf.dump` |

`conf.merge(name, path)` 可叠加同名校验块；`conf.dump(name, path)` 导出合并结果（见 [`test_conf.py`](../src/examples/python/test_conf.py)）。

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
        ctp["ctp_config.json\nPLOUTUS_CTP_CONFIG"]
        instrs["instrs.txt\nopen()"]
    end

    subgraph legacy["参考模板（不经 conf.add）"]
        tpl["template.json / ploutus.json"]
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
    tpl -.->|"exchanges 布局参考"| ctp
```

要点：

- **策略全链路**（Ss → Strategy → Ts）只需四类 conf + 录播 tick；**不**读取 `ctp_config.json`。
- **实盘/CTP demo** 额外需要 `PLOUTUS_CTP_CONFIG`（或 `PLOUTUS_CTP_MD_*` / `PLOUTUS_CTP_TD_*` 环境变量）；JSON 布局与 `template.json` 的 `exchanges` / `run` 段一致。
- **`instrs.txt`** 供 `zmqmd.py`、`amqmd.py` 等订阅列表，**不**经过 `conf_parser_t`。
- **`all_vars_list.conf`** 与四类 conf 无交叉引用，仅演示配置合并。

### `strategy.conf` 与 `strategy_info.conf`

二者格式相同（顶层键 = 策略名）。仓库内差异：

| 文件 | 内容 | 典型脚本 |
|------|------|----------|
| **`strategy_info.conf`** | 含完整 `regression.smoke`（`trading_hours`、`model_type`、`big_sig_*` 等） | `run_factor_*.py`、`trade_server_test.py`、`dump_market_update.py` |
| **`strategy.conf`** | 与上类似，另含 **`rb.1` / `rb.test` 最小 stub**（缺 `model_type`、`trading_hours` 等） | `trade_server.py`、`test_script.py`、`trade_server_v2.py` |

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
| `max_price` / `min_price` | 否 | 涨跌停；缺省 **NaN**；策略设 `has_max_min` 时建议填写；**Trade Server** `position_manage_t::check_price_limit` 在二者均有效时拒单（`EXCEED_PRICE_LIMIT`） |

**使用者**：Ss 订阅、`regression` 换算 tick/乘数、`position_manage` 持仓/保证金/限价风控、`td_console` 手续费 PnL。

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

### 常用字段（`NEXT_TICK_MR` / `regression.smoke`）

| 字段 | 必填 | 说明 |
|------|------|------|
| `pricer_type` | 是 | 策略逻辑类型（见下表） |
| `trade_symbol` | 是 | `symbol_list.conf` 中的 **port 名(品种名)** |
| `size` | 是 | 报单手数 |
| `exec_mode` | 是 | `GFD_LIMIT`、`LIMIT`、`AG_LIMIT`、`MARKET` |
| `signals` | 是* | `signal_name → 系数`；键须存在于 `signals.conf` |
| `take` / `low_take` | 是* | take 模型上下阈值 |
| `model_type` | 是* | 如 `delta`（`use_signal=true` 的 MR 类） |
| `big_sig_pos` / `big_sig_neg` / `big_sig_type` | 是* | 大信号阈值；`big_sig_type` 为 `fixed` 或 `max_open` |
| `max_loss` / `unrealized_max_loss` | 是 | 亏损上限；实际 = 配置 × ticksize × multiplier × size |
| `freeze_seconds` | 是 | 触发亏损暂停秒数 |
| `soft_alert` / `hard_alert` | 是 | 告警距离（**tick 数**，运行时 × ticksize） |
| `stime` / `etime` | 是 | 日盘起止时间 |
| `trading_hours` | 是 | 字符串数组 `"HH:MM-HH:MM"` |
| `force_flat_seconds` / `force_flat_times` | 否 | 强平 |
| `signal_time` | 否 | 默认 `"exchange"` |
| `late_exec` | 否 | take 延迟（纳秒，默认 450） |
| `has_max_min` | 否 | 启用涨跌停逻辑（需 symbol 配 `max_price`/`min_price`） |
| `signal_sample_size` | 否 | `big_sig_type=max_open` 时样本数 |
| `group` | 否 | 字符串数组；缺字段时从组内策略继承（见 `strategy_parser_t`） |

### `pricer_type` 主要取值

| 值 | 说明 |
|----|------|
| `NEXT_TICK_MR` | 路径 A/B 默认；下一 tick MR + take + 大信号 |
| `NEXT_TICK_MR_BIG_SIG` | 大信号变体 |
| `EARLY_NEXT_TICK_MR` | 提前版 |
| `SAME_TICK_PATS` / `SAME_TICK_TAKER` | 同 tick 系列 |
| `NEXT_TICK_SWING` | 需 `stop_loss`、`take_profit` |
| `BAR_INTERVAL` / `VOLUME_BAR` / `VOLUME_REVERSE` / `BAR_TOP` | Bar 类（需 `bar_size` 等） |
| `DAILY_PLAIN` / `INTRADAY_VOLUME` | 不用 signal |

完整示例见 [`config/strategy_info.conf`](../config/strategy_info.conf)。`rb.1`、`rb.test`（在 [`strategy.conf`](../config/strategy.conf)）为 **最小 stub**，缺 `trading_hours` 等，勿作生产模板。

[`fixtures/model_dumper/strategy_info.conf`](../config/fixtures/model_dumper/strategy_info.conf) 仅含单个 `regression.smoke`，供 C++ `demo_model_dumper` 使用。

---

## risk.conf

JSON **对象**；[`position_manage_t::reload_config`](../src/core/trade/position_manage_t.cpp) 读取。解析器：[`risk_parser_t`](../src/core/utils/risk_parser_t.cpp)。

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
| `long_yesterday` / `long_today` | 否 | map | **contract → 多头持仓**（启动灌入，≥ 0） |
| `short_yesterday` / `short_today` | 否 | map | **contract → 空头持仓**（≤ 0） |

### `close_order` 取值

| 值 | 行为 |
|----|------|
| `0` / `1` | 保证金不足时反向开平 |
| `2` / `3` | 直接平今 / 平昨（上期所等常用 **2**） |
| `10` | 不改 direction |

> 缺 `default_max_*` 或未出现在 `max_size` map 中的 port → **max_size=0 → 拒单**（`EXCEED_MAX_POS`）。回测 PnL=0 常见原因之一。详见 [`risk.example.conf`](../config/risk.example.conf) 的 `_meta.note_*`。

### 仓库示例（[`config/risk.conf`](../config/risk.conf)）

```json
{
    "total_margin": 600000,
    "default_max_size": 60,
    "default_max_net_size": 50,
    "max_size": { "rb": 30 },
    "close_order": { "rb": 2 },
    "margin": { "rb": 0.1 }
}
```

---

## ctp_config.json

CTP **Md/Td 连接** JSON，由 C++ demo 经环境变量 **`PLOUTUS_CTP_CONFIG`** 加载（[`demo_ctp_config.hpp`](../src/examples/cpp/demo_ctp_config.hpp)），**不经** `conf.add`。Python CTP 脚本亦可指向同一路径。

### 解析顺序

1. `PLOUTUS_CTP_CONFIG` → JSON 文件
2. 否则 `PLOUTUS_CTP_MD_*` / `PLOUTUS_CTP_TD_*` 环境变量

可选覆盖 exchange 键名：`PLOUTUS_CTP_MD_KEY`、`PLOUTUS_CTP_TD_KEY`。

### 顶层结构

| 键 | 必填 | 说明 |
|----|------|------|
| `name` | 否 | 描述（仅阅读） |
| `exchanges` | 是 | 命名 exchange 对象集合 |
| `run` | 推荐 | 指定默认 Md/Td exchange 名 |

### `exchanges.<name>`（`type: "ctp"`）

| 字段 | Md | Td | 说明 |
|------|:--:|:--:|------|
| `type` | 是 | 是 | 须为 `"ctp"` |
| `ip` | 是 | 是 | Front 地址，如 `tcp://182.254.243.31:30011` |
| `broker` | 是 | 是 | 经纪商代码 |
| `user` | 是 | 是 | 登录名 |
| `password` | 是 | 是 | 登录密码 |
| `appid` | 否 | 是* | 穿透式监管 appid（SimNow：`simnow_client_test`） |
| `authcode` | 否 | 是* | 穿透式 authcode |

### `run` 段

| 字段 | 说明 |
|------|------|
| `md_exchange` | `exchanges` 中的 Md 键名（默认回退 `md_ctp`） |
| `td_exchange` | `exchanges` 中的 Td 键名（默认回退 `td_ctp`） |

### 使用方式

```bash
cp config/ctp_config.example.json /path/to/my_ctp.json   # 填入 SimNow/券商参数
export PLOUTUS_CTP_CONFIG=/path/to/my_ctp.json
export PLOUTUS_CONFIG_DIR=config
./build/ploutus/demo_ctp_live    # 或 demo_zmqsvr_ctp、demo_amqsvr_ctp
```

[`ctp_config.example.json`](../config/ctp_config.example.json) 为可提交模板；本地 `ctp_config.json` 副本由 [`.gitignore`](../.gitignore) 忽略，勿推送远程。

---

## ploutus.json 与 template.json

历史 **ploutus 运行时** 配置（ exchanges / pricers / dbs / run ），**不**通过 `conf.add` 加载。用途：

| 文件 | 说明 |
|------|------|
| [`ploutus.json`](../config/ploutus.json) | 含 CTP + 多个 `sim*` exchange、`pricers`（short_momentum 等）、`dbs.filesys` |
| [`template.json`](../config/template.json) | 更全模板：CTP、LTS、AMQ、`pricers` 多种类型、`run.instruments_file` → `instrs.txt` |

[`demo_ctp_config.hpp`](../src/examples/cpp/demo_ctp_config.hpp) 仅读取 **`exchanges` + `run`** 子集；完整 `ploutus.json` 布局供旧版运行时或其它工具参考。新建 CTP 连接请优先复制 **`ctp_config.example.json`**（字段更少、意图更清晰）。

---

## all_vars_list.conf

**TSV**（制表符分隔）：`因子名\t{JSON}`。供 [`test_conf.py`](../src/examples/python/test_conf.py) 演示：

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
| [`zmqmd.py`](../src/examples/python/zmqmd.py) | ZMQ 行情订阅列表 |
| [`amqmd.py`](../src/examples/python/amqmd.py) | AMQP 行情订阅 |
| [`rem.py`](../src/examples/python/rem.py)、[`xtp.py`](../src/examples/python/xtp.py) 等 | 各柜台 Md 示例 |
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
| 7 | CTP 实盘：`PLOUTUS_CTP_CONFIG` 中 Md/Td front 与账号有效，且 **未提交** 含口令的 JSON |

---

## 使用场景速查

| 场景 | 需加载的配置 | 代表脚本 |
|------|--------------|----------|
| 回放 + Ts + Ss + Strategy | 四类 conf | `run_factor_replay.py`、`trade_server_test.py` |
| 录 market_update + 路径 B 回测 | 四类 conf | `dump_market_update.py`、`run_factor_backtest.py` |
| Ts 骨架（仿真 Td） | 四类 conf（`strategy.conf`） | `trade_server.py` |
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
