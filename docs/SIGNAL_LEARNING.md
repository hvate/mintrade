# 信号（因子）学习指南

> **权威范围**：因子/信号**学习问答**、配置字段白话解释、tv 逐步演算。  
> 架构与 12 种 `var` 公式以 [signal/README.md](../src/core/signal/README.md)、[algorithm/README.md](../src/core/signal/algorithm/README.md) 为准；全链路见 [E2E_PIPELINE.md](E2E_PIPELINE.md)；文档索引见 [docs/README.md](README.md)。

---

## 目录

1. [零基础如何学习项目中的因子计算](#1-零基础如何学习项目中的因子计算)
2. [核心概念：信号 = 因子](#2-核心概念信号--因子)
3. [`signals.conf` 字段要点](#3-signalsconf-字段要点)
4. [`datum_t` 滚动窗口](#4-datum_t-滚动窗口)
5. [核心算法速览（bv / tv / return / vi）](#5-核心算法速览bv--tv--return--vi)
6. [策略如何订阅信号](#6-策略如何订阅信号)
7. [Demo 命令与环境变量](#7-demo-命令与环境变量)
8. [12 种信号类型一览](#8-12-种信号类型一览)
9. [基础数学速查](#9-基础数学速查)
10. [建议阅读顺序](#10-建议阅读顺序)
11. [深入：tv 订单流信号](#11-深入tv-订单流信号)
12. [tv TYPE 完整逐步演算](#12-tv-type-完整逐步演算)
13. [tv PXDIFF 对比演算](#13-tv-pxdiff-对比演算)
14. [信号与策略的交互（概要）](#14-信号与策略的交互概要)
15. [附录：关键文件索引](#附录关键文件索引)

---
## 1. 零基础如何学习项目中的因子计算

### 先建立直觉

**因子/信号** = 从行情数据里算出一个数字，用来判断价格可能往哪走。

例如：

- 买盘挂单量远大于卖盘 → 买方更强 → 价格可能上涨
- 最近 5 秒价格涨了 0.3% → 短期动量
- 螺纹钢涨、铁矿石没跟上 → 跨品种相对强弱

本项目统一叫 **信号（signal）**，不叫「因子」或「alpha」。算出来的数存在 `signal_t.value` 里，由 Signal Server（缩写 **Ss**）发布，策略（如 `regression_t`）按系数加权消费。

### 学习路线（约 2–3 周）

| 阶段 | 做什么 |
|------|--------|
| **第 1 周** | 读 §2 核心概念；打开 [`signals.conf`](../config/signals.conf)；读 [`datum_t.h`](../src/core/signal/algorithm/datum_t.h)、[`ret_t.cpp`](../src/core/signal/algorithm/ret_t.cpp) |
| **第 2 周** | [`algorithm_factory_t.cpp`](../src/core/signal/algorithm_factory_t.cpp)、[`bv_t.cpp`](../src/core/signal/algorithm/bv_t.cpp)、[`calc_t.cpp`](../src/core/signal/calc_t.cpp)；本文 §11–13 tv 演算 |
| **第 3 周** | [`vi_t.cpp`](../src/core/signal/algorithm/vi_t.cpp)；[`regression_t_initialization.cpp`](../src/core/pricer/strategy/regression_t_initialization.cpp) 的 `init_signal`；跑 `demo_signal_factor_print` 或 [`run_factor_replay.py`](../src/examples/python/backtest/run_factor_replay.py) |

与 [LEARNING.md Phase 3](LEARNING.md) 及 [signal/README §16](../src/core/signal/README.md#16-使用示例signal-七步) 一致。

### 推荐资源

- [可汗学院 - 统计与概率入门](https://www.khanacademy.org/math/statistics-probability)（平均数、方差两节即可）
- 权威公式：[algorithm/README.md](../src/core/signal/algorithm/README.md)（12 种 `var` 逐条说明）

---

## 2. 核心概念：信号 = 因子

本项目**不使用**「因子」「alpha」等术语，统一称为 **信号（signal）**。

| 业界术语 | 本项目术语 |
|----------|------------|
| 因子 / Factor | 信号 / Signal |
| 因子计算 | `src/core/signal/` 模块 |
| 因子值 | `signal_t.value` |
| 因子服务 | Signal Server（`signal_server_t`，缩写 Ss） |

核心代码目录：

```
src/core/signal/
├── calc_t.cpp/h              ← 每个信号名的计算器（单例共享）
├── algorithm_factory_t.cpp   ← 信号名 → 算法类 + calc/pwr/mode 绑定
├── signal_server_t.cpp       ← 入口：SUB_SIG / SUB_SYM、map_reducer 路由
├── map_reducer_t.cpp         ← 按合约 fan-out PUB_MKT
├── cacher_t.cpp / pinger_t.cpp  ← 本地订阅：写缓存 + 批次末空脉冲
└── algorithm/                ← 12 种算法实现
    ├── datum_t.h             ← 滚动时间窗口（所有信号的基础）
    ├── ret_t.cpp             ← 收益率（最简单）
    ├── bv_t.cpp              ← 买卖量不平衡
    ├── tv_t.cpp              ← 成交量/订单流
    └── ...
```

Python 组装：`ss = mkt.Ss(md, multithread=False)`（回放建议关多线程，见 [signal/README.md §14](../src/core/signal/README.md#14-多线程选项multithread)）。

---

## 3. `signals.conf` 字段要点

配置在 [`config/signals.conf`](../config/signals.conf)，由 `conf_t::reset("signal", ...)` 加载。**JSON 字段为准**，信号名字符串仅作键名。

### 3.1 常用字段

| 字段 | 含义 | 示例 |
|------|------|------|
| `var` | 算法类型（12 种之一） | `"bv"`、`"tv"`、`"return"` |
| `len` | 滚动窗口长度（**秒**） | `1`、`5`、`30` |
| `calc` | 两量如何组合 | `DIFF`、`RATIO`、`TYPE`、`PXDIFF` |
| `pwr` | 幂变换 | `LINEAR`、`SQRT`、`LOG` |
| `mode` | 窗口内如何汇总 | `SELF`、`SHIFT`、`AVG` |
| `field` | 取价字段 | `lastprice`、`midprice` 等 |
| `port` / `dep` | 主/依赖合约（跨品种 `rel`） | `"rb"`、`"hc"` |

### 3.2 配置示例

```json
"rb_bv_DIFF_LINEAR_SHIFT_1s": {
    "var": "bv",
    "calc": "DIFF",
    "pwr": "LINEAR",
    "mode": "SHIFT",
    "len": 1
}
```

命名习惯 `{合约}_{var}_{calc}_{pwr}_{mode}_{len}s`，便于人读；**运行时以 JSON 为准**。

### 3.3 mode 三选一

| mode | 公式（窗口满后） | 何时用 |
|------|------------------|--------|
| `SELF` | 取最新样本 | 看当前水平 |
| `SHIFT` | 最新 − 最旧 | 看 len 秒内**变化量**（工厂设 `keep_extra=1`） |
| `AVG` | 最新 − 窗口均值 | 看偏离近期平均 |

完整字段与非法组合见 [algorithm/README.md §2](../src/core/signal/algorithm/README.md#2-公共机制)、[CONFIG.md](CONFIG.md)。

---

## 4. `datum_t` 滚动窗口

所有算法共用的 **时间滚动样本 deque**（[`datum_t.h`](../src/core/signal/algorithm/datum_t.h)）。

### 4.1 每个 tick 做什么

```
process() 构造 { exchange_time, val } → datum_.add()
  → push_back → 更新 sum_ → check_ready() → clean_oldest()
```

- **就绪**：`back.time - front.time >= len`（秒→纳秒）→ `is_ready()==true`（之后恒 true）
- **未就绪**：`calc_t` 不调用 `get_val()`，策略收不到新因子

### 4.2 `keep_extra` 与 SHIFT

| `keep_extra` | 场景 | 效果 |
|--------------|------|------|
| `0` | SELF / AVG | 窗口跨度 = 最旧 ↔ 最新 |
| `1` | SHIFT（或 `return` 等写死） | 多留 1 个**锚点**样本在队首，有效跨度从 `datum_[1]` 算起 |

`clean_oldest()` 在窗口过长时 `pop_front`，使有效区间始终约 **len 秒**。  
SHIFT 小例（len=1s）：tick 在 t0、t1、t2… 递增，就绪后 deque 形如 `[锚点@t0, …, 最新@tN]`，`get_val` 用 `back - front`。

### 4.3 与 `signals.conf` 的对应

- `len` → 构造 `datum_t(secs, keep_extra)`
- `mode=SHIFT` → `_get_keep_extra()` 返回 `1`

细节与代码注释见 [`datum_t.h`](../src/core/signal/algorithm/datum_t.h)。

---

## 5. 核心算法速览（bv / tv / return / vi）

| var | 一句话 | 典型配置 |
|-----|--------|----------|
| **bv** | 买一/卖一**挂单量**不平衡，经 calc/pwr/mode | `calc=DIFF`, `mode=SHIFT`, `len=1` |
| **tv** | **已成交**方向（TYPE）或 last vs 均价（PXDIFF） | `calc=TYPE`, `len=5` |
| **return** | 窗口首尾价格比的对数收益 | `field=lastprice`, `len=30`，写死 `keep_extra=1` |
| **vi** | 窗口内逐 tick 波动的标准差 | `field=lastprice`, `std=5`, `len=30` |

- **bv vs tv**：bv 看盘口**未成交**意愿；tv 看**已成交**方向（见 §11）。
- 12 种完整公式：[algorithm/README.md §4](../src/core/signal/algorithm/README.md#4-逐个算法详解)。

---

## 6. 策略如何订阅信号

策略侧不实现因子，只 **SUB_SIG → 等 ACK → 读 PUB_SIG 缓存**。

### 6.1 初始化（`init_signal`）

[`regression_t_initialization.cpp`](../src/core/pricer/strategy/regression_t_initialization.cpp)：

1. 读 `strategy_info.conf` 的 `signals`：`{ 信号名: 系数 }`
2. `stat_.signal_ready = 信号个数`（待 ACK 计数）
3. 对每个信号 `subscribe_signal(name, strategy)` → **`SUB_SIG`**（`is_local=true`）

### 6.2 运行时

| 消息 | 策略侧 |
|------|--------|
| `ACK_SIG` | 订阅成功 → `signal_ready--`；全部 ACK 后可进入 READY |
| `PUB_SIG` | 本地订阅为**空脉冲**，值在 `cacher_t`；`update_signal()` 按系数加权 |

消息语义：[SENDER_RECEPTOR.md §信号 Ss](SENDER_RECEPTOR.md#信号-ss0x200x)。下单逻辑见 [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)。

---

## 7. Demo 命令与环境变量

### 7.1 常用环境变量

| 变量 | 默认 | 作用 |
|------|------|------|
| `PLOUTUS_CONFIG_DIR` | 仓库根 `config/` | `signals.conf` / `strategy_info.conf` 目录 |
| `PLOUTUS_STRATEGY` | `regression.smoke` | 策略名 |
| `PLOUTUS_TRADING_DAY` | `20161111` | 回放交易日 |
| `PLOUTUS_SIGNAL_NAME` | — | 单因子打印 demo 指定信号名 |

### 7.2 建议命令

```bash
# 列出 signals.conf 条目
python2 src/examples/python/tools/list_signals_conf.py

# C++：打印单因子（需已编译 demo_signal_factor_print）
./build/ploutus/demo_signal_factor_print

# Python：因子 + 策略回放
python2 src/examples/python/backtest/run_factor_replay.py
```

Signal 七步与更多 demo：[signal/README.md §16](../src/core/signal/README.md#16-使用示例signal-七步)、[examples/cpp/README.md](../src/examples/cpp/README.md)。

---

## 8. 12 种信号类型一览

| 代码 | 含义 | 难度 | 典型字段 |
|------|------|------|----------|
| `return` | 价格收益率 | ⭐ | `field`, `len` |
| `bo` | 买卖价差（tick 数） | ⭐ | `mode`, `len` |
| `bd` | 买一/卖一量比变化 | ⭐⭐ | `pwr`, `len` |
| `bv` | 买卖量不平衡 | ⭐⭐ | `calc`, `pwr`, `mode`, `len` |
| `wd` | 价格偏离量加权均价 | ⭐⭐ | `field`, `mode`, `len` |
| `vi` | 波动率 | ⭐⭐⭐ | `field`, `mode`, `len`, `std` |
| `tv` | 成交量/订单流 | ⭐⭐⭐ | `calc`, `pwr`, `len` |
| `rel` | 跨品种相对强弱 | ⭐⭐⭐ | `port`, `dep`, `beta`, `len` |
| `dv` / `ov` / `do` | 成交量/持仓量相关 | ⭐⭐ | `len` |
| `ts` | 价格动量 / 盘口 skew | ⭐⭐ | `field`, `pwr`, `mode`, `len` |

全表公式与数字例：[algorithm/README.md §4](../src/core/signal/algorithm/README.md#4-逐个算法详解)。  
覆盖全部 `var` 的示例配置：[`all_vars_list.conf`](../config/all_vars_list.conf)。

---

## 9. 基础数学速查

| 概念 | 白话 | 代码位置 |
|------|------|----------|
| 加减乘除 | 四则运算 | 到处 |
| 平均数 | 总和 ÷ 个数 | `datum_t::get_mean()` |
| 变化量 | 现在 − 以前 | `mode=SHIFT` |
| 比例 | A ÷ B | `calc=RATIO` |
| 对数 log | 看「涨了百分之几」 | `return`, `rel`, `pwr=LOG` |
| 平方根 sqrt | 压缩大数值 | `pwr=SQRT`, `tv` TYPE |
| 标准差 | 波动幅度 | `vi_t` |

### 通用变换（algorithm_factory_t.cpp）

```cpp
_ratio(v1, v2, tick)   = v1 / v2 / tick
_diff(v1, v2, tick)    = (v1 - v2) / tick
_shift(newest, oldest)  = newest - oldest
_avg(newest, sum, size) = newest - sum/size
```

---

## 10. 建议阅读顺序

按「先窗口、后算法、再发布、最后策略」：

| 顺序 | 文件 | 关注点 |
|------|------|--------|
| 1 | [`datum_t.h`](../src/core/signal/algorithm/datum_t.h) | `add` / `is_ready` / `keep_extra` / `clean_oldest` |
| 2 | [`algorithm_factory_t.cpp`](../src/core/signal/algorithm_factory_t.cpp) | `create()`、`_get_post`、`_get_keep_extra` |
| 3 | [`ret_t.cpp`](../src/core/signal/algorithm/ret_t.cpp) | 最简单因子 |
| 4 | [`bv_t.cpp`](../src/core/signal/algorithm/bv_t.cpp) | calc + pwr + mode 完整范例 |
| 5 | [`calc_t.cpp`](../src/core/signal/calc_t.cpp) | Tick → `PUB_SIG` |
| 6 | [`signal_server_t.cpp`](../src/core/signal/signal_server_t.cpp) | `SUB_SIG` 路由 |
| 7 | [`tests/signal/bv_test.cpp`](../tests/signal/bv_test.cpp) | 单元测试 |
| 8 | [`regression_t_initialization.cpp`](../src/core/pricer/strategy/regression_t_initialization.cpp) | `init_signal` |
| 9 | 配置 | [`all_vars_list.conf`](../config/all_vars_list.conf)、[`tests/config_fake.h`](../tests/config_fake.h) |

---

## 11. 深入：tv 订单流信号

**tv = Trade Volume**，衡量最近一段时间里成交是偏买方还是偏卖方。

### 两种变体

| 配置示例 | calc | 含义 |
|----------|------|------|
| `rb_tv_TYPE_5s` | TYPE | 按买卖方向统计成交量 |
| `rb_tv_PXDIFF_5s_SQRT` | PXDIFF | 比较最新价 vs 成交均价 |

### 每个 Tick 的处理流程

```
mid_px = (bid[0].price + ask[0].price) / 2

vol_diff      = 当前 volume − 上一 Tick volume
turnover_diff = 当前 turnover − 上一 Tick turnover
avg_px        = turnover_diff / (vol_diff × multiplier)   （vol_diff > 0 时）

→ TYPE 或 PXDIFF 权重函数
→ 累加 cum_val1 / cum_val2
→ 存入滚动窗口
```

### TYPE：判断买卖方向

```
成交均价 > 上一个中间价 → 买方主动 → val1 = +vol_diff
成交均价 < 上一个中间价 → 卖方主动 → val1 = −vol_diff
成交均价 = 中间价        → 方向不明 → val1 = 0
无新成交                 → val1 = 0, val2 = 0
```

最终输出：`sqrt(v1 / v2)`（v1=净买卖量，v2=总成交量）

### PXDIFF：价格偏离

```
有成交 → val1 = lastprice, val2 = avg_px
无成交 → val1 = 0, val2 = 0
```

最终输出：`pwr((v1 − v2) / ticksize)`（LINEAR/SQRT/LOG 可选）

### TYPE vs PXDIFF

| | TYPE | PXDIFF |
|---|------|--------|
| 核心问题 | 买方多还是卖方多？ | 最新价相对成交价偏高还是偏低？ |
| 度量维度 | 成交量方向 | 价格位置 |
| 策略权重示例 | `rb_tv_TYPE_2s`: +0.167 | `rb_tv_PXDIFF_30s_SQRT`: −0.063 |

### 与其他因子的区别

| 因子 | 看什么 | 数据来源 |
|------|--------|----------|
| **bv** | 盘口挂单量不平衡 | bid/ask 挂单量（未成交） |
| **tv** | 实际成交的方向 | turnover/volume（已成交） |
| **return** | 价格涨跌幅 | lastprice |
| **wd** | 价格偏离加权中间价 | 挂单量加权 |

**bv 看「想买卖的意愿」，tv 看「已经成交的方向」**——成交比挂单更接近真实意图。

---

## 12. tv TYPE 完整逐步演算

### 场景

- 信号：`rb_tv_TYPE_5s`
- 合约：螺纹钢，multiplier=10，ticksize=1

### 原始 Tick 数据

| # | 时间 | bid | ask | lastprice | volume | turnover |
|---|------|-----|-----|-----------|--------|----------|
| T0 | 09:30:00 | 3500 | 3501 | 3500 | 10,000 | 350,000,000 |
| T1 | 09:30:01 | 3500 | 3501 | 3501 | 10,008 | 350,280,080 |
| T2 | 09:30:02 | 3499 | 3500 | 3499 | 10,013 | 350,455,030 |
| T3 | 09:30:03 | 3499 | 3500 | 3499 | 10,013 | 350,455,030 |
| T4 | 09:30:04 | 3500 | 3501 | 3501 | 10,025 | 350,875,150 |
| T5 | 09:30:05 | 3499 | 3500 | 3498 | 10,028 | 350,980,090 |
| T6 | 09:30:06 | 3500 | 3501 | 3502 | 10,034 | 351,190,210 |

### 逐 Tick 计算

| Tick | vol_diff | avg_px | vs prev_mid | val1 | val2 | cum_val1 | cum_val2 |
|------|----------|--------|-------------|------|------|----------|----------|
| T0 | 0 | — | — | 0 | 0 | 0 | 0 |
| T1 | +8 | 3501 | 买 | +8 | 8 | 8 | 8 |
| T2 | +5 | 3499 | 卖 | −5 | 5 | 3 | 13 |
| T3 | 0 | — | — | 0 | 0 | 3 | 13 |
| T4 | +12 | 3501 | 买 | +12 | 12 | 15 | 25 |
| T5 | +3 | 3498 | 卖 | −3 | 3 | 12 | 28 |
| T6 | +6 | 3502 | 买 | +6 | 6 | 18 | 34 |

### T5 时刻（窗口首次就绪）

```
v1 = 12（净买入 12 手）
v2 = 28（总成交 28 手）
信号值 = sqrt(12/28) ≈ 0.655  → 买方占优
```

### T6 时刻（窗口滑动，弹出 T0）

```
v1 = 18, v2 = 34
信号值 = sqrt(18/34) ≈ 0.728  → 买方力量增强
```

### 注意点

1. **第一笔 Tick 不产生权重**（`datum_.empty()` 时不算 diff）
2. **volume/turnover 是当日累计值**，必须用差分
3. **负数信号**：v1 < 0 时输出 `−sqrt(|v1|/v2)`

---

## 13. tv PXDIFF 对比演算

使用与 TYPE **完全相同**的 7 笔 Tick。

### 逐 Tick 计算

| Tick | val1 (lastprice) | val2 (avg_px) | val1−val2 |
|------|------------------|---------------|-----------|
| T0 | 0 | 0 | 0 |
| T1 | 3501 | 3501 | 0 |
| T2 | 3499 | 3499 | 0 |
| T3 | 0 | 0 | 0 |
| T4 | 3501 | 3501 | 0 |
| T5 | 3498 | 3498 | 0 |
| T6 | 3502 | 3502 | 0 |

### 结果对比

| 时刻 | TYPE 信号 | PXDIFF 信号 |
|------|-----------|-------------|
| T5 | **+0.655** | **0** |
| T6 | **+0.728** | **0** |

本组数据中每个 Tick 的 `lastprice = avg_px`，故 PXDIFF = 0。

若 T4 的 `lastprice` 改为 3503（最后一笔被拉高），而 `avg_px` 仍为 3501：

```
v1 − v2 = 2
PXDIFF 信号 = sqrt(2) ≈ 1.414  → 最新价整体偏高
```

TYPE 信号不变（仍 ≈ 0.655），因为 TYPE 不看 lastprice。

---

## 14. 信号与策略的交互（概要）

Signal 层职责在 **`PUB_SIG` 把 `value` 交给策略**；之后如何变成买卖决策属于 pricer，详见 [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)。

### 加权合成（线性模型）

```cpp
raw_value = Σ (系数_i × 信号值_i)

// model_type = "delta" 时：
signal_value = raw_value

// 其他 model_type：
signal_value = (exp(raw_value/1000) - 1) × mid_px / ticksize
```

**手算示例**（tv 相关信号）：

| 信号 | 值 | 系数 | 贡献 |
|------|-----|------|------|
| rb_tv_TYPE_2s | 0.655 | +0.167 | +0.109 |
| hc_tv_TYPE_5s | 0.40 | +0.234 | +0.094 |
| rb_tv_PXDIFF_30s_SQRT | 0 | −0.063 | 0 |

完整 pricer 列表与数值例：[SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md)。
---
## 附录：关键文件索引

| 文件 | 作用 |
|------|------|
| `src/core/signal/algorithm/datum_t.h` | 滚动窗口 |
| `src/core/signal/algorithm_factory_t.cpp` | 公式大全、mode/keep_extra |
| `src/core/signal/algorithm/tv_t.cpp` | tv 订单流 |
| `src/core/signal/algorithm/bv_t.cpp` | 盘口量不平衡 |
| `src/core/signal/algorithm/ret_t.cpp` | 收益率 |
| `src/core/signal/algorithm/vi_t.cpp` | 波动率 |
| `src/core/signal/calc_t.cpp` | 计算与发布 |
| `src/core/signal/cacher_t.cpp` | 信号值缓存 |
| `src/core/signal/signal_server_t.cpp` | 信号服务入口 |
| `src/core/pricer/strategy/regression_t.cpp` | 策略 `recv` / `update_signal` |
| `src/core/pricer/strategy/regression_t_initialization.cpp` | `init_signal` |
| `src/core/pricer/strategy/subscriber_t.cpp` | `SUB_SIG` 本地订阅 |
| `tests/config_fake.h` | 测试配置示例 |
| `tests/signal/bv_test.cpp` | bv 单元测试 |
| `tests/signal/ss_test.cpp` | Ss 集成测试 |
| `config/signals.conf` | 示例信号定义 |
| `config/all_vars_list.conf` | 12 种 var 示例 |

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **Signal Server 架构、七步 demo** | [signal/README.md](../src/core/signal/README.md) |
| **12 种 `var` 算法（权威公式）** | [algorithm/README.md](../src/core/signal/algorithm/README.md) |
| **消息模型、SUB_SIG/PUB_SIG 语义** | [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md) |
| **全链路（Md→下单，阶段 1–7）** | [E2E_PIPELINE.md](E2E_PIPELINE.md) |
| **因子 → 下单价格/手数** | [SIGNAL_TO_ORDER.md](SIGNAL_TO_ORDER.md) |
| **四类 JSON 配置** | [CONFIG.md](CONFIG.md) |
| **回测路径 A/B** | [BACKTEST.md](BACKTEST.md) |
| **学习路径 Phase 0–8** | [LEARNING.md](LEARNING.md) |
| **C++ demo 索引（37 个）** | [examples/cpp/README.md](../src/examples/cpp/README.md) |
| **文档总索引** | [docs/README.md](README.md) |
