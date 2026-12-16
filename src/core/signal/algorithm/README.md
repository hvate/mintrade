# 因子算法（`src/core/signal/algorithm/`）

本目录实现 Signal Server 的 **12 种因子算法**：每个 tick 读 `market_data_t`，写入时间窗口 `datum_t`，就绪后输出一个 `double`。工厂 [`algorithm_factory_t.cpp`](../algorithm_factory_t.cpp) 按 `signals.conf` 里的 **`var`** 字段选择具体类。

上层链路（订阅、`calc_t`、策略加权）见 [上级 README](../README.md)。本文只讲 **算法本身**：算什么、用什么字段、配置怎么写。

---

## 1. 导读

### 1.1 目录里有什么

| 文件 | 作用 |
|------|------|
| `algorithm_i.h` | 抽象接口：`process` / `is_ready` / `get_val` |
| `datum_t.h` | 按 **交易所时间戳** 滚动的样本 deque + 窗口统计 |
| `*_t.h` / `*_t.cpp` | 12 个具体算法类 |
| [`../algorithm_factory_t.cpp`](../algorithm_factory_t.cpp) | 读配置 → 绑定 calc/pwr/mode 函数 → `new xxx_t(...)` |

### 1.2 工厂如何选算法

`algorithm_factory_t::create(信号名)` 流程：

1. `signal_parser_t` 从 `conf_t` 的 `"signal"` 段读出该名的 JSON（**参数以 JSON 为准，不是从名字字符串解析**）。
2. 取 `var` 字段，进入 `if/else` 分派到对应 `*_t`。
3. 按 `var` 类型再注入 `_get_calc`、`_get_pwr`、`_get_post`（mode）、`_get_field` 等函数指针。

```303:414:src/core/signal/algorithm_factory_t.cpp
std::shared_ptr<algorithm_i> algorithm_factory_t::create(const std::string & signal)
{
    if (signal_parser_t::get_var(signal) == "bv")
    {
        return std::shared_ptr<algorithm_i>(
                new bv_t(
                    _get_calc(signal),
                    _get_pwr(signal),
                    _get_post(signal),
                    _get_keep_extra(signal),
                    signal_parser_t::get_len(signal),
                    symbol_parser_t::get_ticksize(signal_parser_t::get_port(signal))));
    }
    else if (signal_parser_t::get_var(signal) == "rel")
    {
        // ...
    }
    // ... tv, vi, wd, dv, ov, do, ts, bd, bo, return
}
```

支持的 `var` 列表与 [`signal_parser_t::is_valid`](../../utils/signal_parser_t.cpp) 一致：`bv`、`rel`、`return`、`tv`、`vi`、`wd`、`dv`、`ov`、`do`、`ts`、`bd`、`bo`。

---

## 2. 公共机制

### 2.1 时间窗口 `datum_t`

可以把 `datum_t` 想成 **「最近 N 秒的记事本」**：

- 构造时传入 `len`（秒），内部换成纳秒 `nanos_`。
- 每个 tick 调用 `add({time, val})`；`time` 用 **`md.timestamps().exchange()`**。
- **就绪条件**：队首与队尾时间差 ≥ `len` 秒 → `is_ready()==true`。
- **清理**：超出窗口的最旧样本会被弹出；窗口内维护 `sum_` 供 `AVG` 模式使用。

`mode=SHIFT` 时工厂设 `keep_extra=1`，窗口在时间上多留 **1 个** 旧样本，以便「最新 − 最旧」有意义：

```297:300:src/core/signal/algorithm_factory_t.cpp
    size_t _get_keep_extra(const std::string & signal)
    {
        return (signal_parser_t::get_mode(signal) == "SHIFT" ? 1 : 0);
    }
```

部分算法（`return`、`dv`、`ov`、`do`、`bd`、`rel`）在代码里 **写死** `keep_extra=1`，等价于固定 SHIFT 语义。

### 2.2 calc → pwr → mode 流水线

多数因子每 tick 先算一个 **中间量**，窗口满后再做 **后处理**。工厂里三类函数：

| 阶段 | 配置字段 | 可选值 | 大白话 |
|------|----------|--------|--------|
| **calc** | `calc` | `DIFF` / `RATIO` / `TYPE` / `PXDIFF` | 两个量怎么组合（差、比、成交方向、价差） |
| **pwr** | `pwr` | `LINEAR` / `SQRT` / `LOG` | 对中间量做线性、开方、取对数（带符号） |
| **mode** | `mode` | `SELF` / `SHIFT` / `AVG` | 窗口内怎么汇总 |

**mode 公式**（`post_func_t`，参数：最新值、最旧值、窗口 sum、样本数）：

| mode | 公式 | 含义 |
|------|------|------|
| `SELF` | 取最新样本 | 看当前水平 |
| `SHIFT` | 最新 − 最旧 | 看窗口内变化量 |
| `AVG` | 最新 − 窗口均值 | 看偏离近期平均的程度 |

**pwr 要点**（[`algorithm_factory_t.cpp`](../algorithm_factory_t.cpp)）：

- `LINEAR`：原样返回。
- `SQRT`：正数开方，负数对绝对值开方再取负。
- `LOG`：对 \|v\|>1 取 log；\|v\|≤1 时返回 0（避免 log(0)）。
- `bv` / `bd` 配 `LOG` 时用 **log(√\|v\|)**（`_log_sqrt`），不是普通 log。
- `rel` **忽略配置里的 pwr**，工厂固定 `_log`。

**calc 要点**（用于 `bv` 等）：

| calc | 公式 | 变量含义 |
|------|------|----------|
| `DIFF` | `(v1 − v2) / tick` | 量差，除以 spread tick |
| `RATIO` | `v1 / v2 / tick` | 量比，再除以 tick |

`tick` 在 `bv` 里不是固定的 `symbol_list.ticksize`，而是 **`sqrt((ask−bid)/ticksize)`**（用盘口价差估计有效 tick）。

### 2.3 无效行情

所有算法的 `process` 开头都会检查 `protobuf::is_valid(md)`，无效则 **跳过本 tick**（不写入窗口）。

---

## 3. 因子类型一览表

| `var` | 类 | 看什么数据 | 典型配置字段 |
|-------|-----|-----------|-------------|
| `bv` | `bv_t` | 买一/卖一 **挂单量** + 价差 | `calc`, `pwr`, `mode`, `len` |
| `tv` | `tv_t` | **成交量**、成交额、盘口 mid | `calc`, `pwr`（PXDIFF 时）, `len` |
| `rel` | `rel_t` | 主力与 **dep** 合约 **最新价** | `port`, `dep`, `beta`, `len` |
| `return` | `ret_t` | `lastprice` 或 **mid** | `field`, `len` |
| `vi` | `vi_t` | 价格序列的 **逐 tick 波动** | `field`, `mode`, `len`, `std` |
| `wd` | `wd_t` | 价格 vs 盘口 **量加权均价** | `field`, `mode`, `len` |
| `dv` | `dv_t` | **成交量** 短窗 vs 长窗变化 | `len` |
| `ov` | `ov_t` | **持仓量** vs **成交量** 变化 | `len` |
| `do` | `do_t` | **持仓量** 短窗 vs 长窗变化 | `len` |
| `ts` | `ts_t` | 价格变化 / **盘口 skew** | `field`, `pwr`, `mode`, `len` |
| `bd` | `bd_t` | 买一量 / 卖一量 **比** | `pwr`, `len` |
| `bo` | `bo_t` | **买卖价差**（tick 归一） | `mode`, `len` |

---

## 4. 逐个算法详解

### 4.1 `bv` — `bv_t`（Book Volume，盘口量）

**大白话**：比较买一和卖一挂单谁更「厚」，再在一个时间窗口里看这种不平衡 **变了多少**。

**输入字段**

| 字段 | 用途 |
|------|------|
| `bid(0).volume` | 买一量 v1 |
| `ask(0).volume` | 卖一量 v2 |
| `bid(0).price`, `ask(0).price` | 算 spread tick |
| `timestamps().exchange()` | 窗口时间 |

**每 tick 计算**

1. `tick = sqrt((ask价 − bid价) / symbol_ticksize)`
2. `raw = calc(v1, v2, tick)` → DIFF 或 RATIO
3. `sample = pwr(raw)` 写入 `datum_t`

**输出**

`get_val = mode(窗口内 sample 序列)`，即 SELF / SHIFT / AVG。

**支持的 calc / pwr / mode**

| calc | pwr | mode |
|------|-----|------|
| `DIFF`, `RATIO` | `LINEAR`, `SQRT`, `LOG`（LOG→log-sqrt） | `SELF`, `SHIFT`, `AVG` |

**配置示例**

```json
"rb_bv_DIFF_LINEAR_SHIFT_1s": {
    "port": "rb", "var": "bv", "calc": "DIFF", "pwr": "LINEAR",
    "mode": "SHIFT", "len": 1
}
```

**数字小例子**（与 [`bv_test.cpp`](../../../../tests/signal/bv_test.cpp) 一致）

- bid 654@17，ask 654321@34，ticksize=1  
- `tick = sqrt(17) ≈ 4.12`  
- DIFF：`raw = (654 − 654321) / sqrt(17)`（卖压远大于买压）  
- LINEAR 不变；窗口 1 秒 SHIFT → 输出 = 最新 raw − 1 秒前 raw  
- 若两 tick 量相同 → 差分为 **0**

**注意事项**

- spread 极窄时 `tick` 很小，DIFF/RATIO 会被放大，需自行评估。
- 不认识的 field/calc/pwr/mode 值在订阅时就被拒：`algorithm_factory_t::is_supported` 返回 false，Ss 回拒绝的 `ACK_SIG`，ERROR 日志写明哪一项（见 [signal/README §12](../README.md)）。

---

### 4.2 `tv` — `tv_t`（Trade Volume，成交方向/价差）

**大白话**：根据 **新成交** 的均价相对上一 mid 偏高还是偏低，给成交量加正负号，看一段时间里 **主动买/卖有多偏**；或比较 **最新价与成交均价的累积差**。

**输入字段**

| 字段 | 用途 |
|------|------|
| `volume`, `turnover` | 算本 tick 成交量 `vol_diff`、均价 `avg_px` |
| `bid/ask(0).price` | mid = (bid+ask)/2 |
| `lastprice` | PXDIFF 模式权重 |
| `multiplier`（来自 symbol_list） | `avg_px = turnover_diff / (vol_diff × multiplier)` |

**每 tick 计算**

1. 与上一 tick 比：`vol_diff = volume − 上tick volume`（≤0 时不更新均价）
2. `weight_func` 得到 `(val1, val2)`，累加到 `cum_val1/2`
3. 窗口内：`v1 = 窗口 cum_val1 增量`，`v2` 同理
4. `get_val = tv_pwr(v1, v2, ticksize)`

**calc=TYPE**（成交方向）

- `vol_diff==0` → 权重 (0, 0)
- 均价 > 上一 mid → `(+vol_diff, |vol_diff|)`（偏主动买）
- 均价 < 上一 mid → `(-vol_diff, |vol_diff|)`（偏主动卖）
- 输出：`sqrt(v1 / v2)`（v2=0 时返回 0）

**calc=PXDIFF**（价差累积）

- 有成交时权重 = `(lastprice, avg_px)`
- 输出：`pwr((v1 − v2) / ticksize)`，`pwr` 可选 LINEAR / SQRT / LOG（LOG→log-sqrt）

**支持的组合**

| calc | pwr | mode |
|------|-----|------|
| `TYPE` | 固定 `sqrt(v1/v2)`，**无 mode** | — |
| `PXDIFF` | `LINEAR`, `SQRT`, `LOG` | — |

**配置示例**

```json
"rb_tv_TYPE_5s": {
    "port": "rb", "var": "tv", "calc": "TYPE", "len": 5
},
"rb_tv_PXDIFF_5s_SQRT": {
    "port": "rb", "var": "tv", "calc": "PXDIFF", "pwr": "SQRT", "len": 5
}
```

**注意事项**

- TYPE 不看 `mode`；窗口满前不发布。
- 首 tick 无上一笔，`vol_diff` 通常为 0，权重为 0。
- 集成测试见 [`ss_test.cpp`](../../../../tests/signal/ss_test.cpp)（`rb_tv_TYPE_5s`、`rb_tv_PXDIFF_5s_SQRT`）。

---

### 4.3 `rel` — `rel_t`（Relative / 相对价差）

**大白话**：主力合约（`port`）涨了多少，减去 **beta 倍** 对冲腿（`dep`）的涨幅，再取对数——类似 **「涨多了还是涨少了相对 rb」**。

**输入字段**

| 字段 | 用途 |
|------|------|
| `contract` | 区分写入 `src_datum_` 还是 `dep_datum_` |
| `lastprice` | 归一化：`price / ticksize` |
| `timestamps().exchange()` | 双窗口各 rolling `len` 秒 |

**计算公式**

```
src_shift = src_最新价/tick − src_最旧价/tick
dep_shift = dep_最新价/tick − dep_最旧价/tick
输出 = log( src_shift − beta × dep_shift )   // 工厂固定 log，配置 pwr 无效
```

两窗口均 `keep_extra=1`；**两边都 ready** 才算 ready。

**支持的 calc / pwr / mode**

| 字段 | 支持 |
|------|------|
| `dep`, `beta`, `len` | 必填 |
| `pwr`, `mode`, `calc` | **不支持**（pwr 固定 log） |

**配置示例**

```json
"i_rel_rb_60s_1": {
    "port": "i", "dep": "rb", "var": "rel",
    "beta": 1, "len": 60
}
```

**注意事项**

- Signal Server 需对 **port 与 dep 两个合约** 都订阅行情；任一侧未 ACK 则不发布。
- `beta=0` 时等价于只看主力绝对变化（再 log）。

---

### 4.4 `return` — `ret_t`（对数收益）

**大白话**：窗口首尾价格涨跌幅，用 **对数收益 ×1000** 表示，方便跨品种比较。

**输入字段**

| 字段 | 用途 |
|------|------|
| `field=lastprice` | `md.lastprice()` |
| `field=mid` | `(bid(0)+ask(0))/2` |

**计算公式**

```
输出 = 1000 × log( 窗口最新价 / 窗口最旧价 )
```

窗口固定 `keep_extra=1`（首尾各留一点）。**无** calc/pwr/mode 配置。

**配置示例**

```json
"hc_return_lastprice_10s": {
    "port": "hc", "var": "return", "field": "lastprice", "len": 10
}
```

**注意事项**

- 最旧价为 0 或负会导致 log 异常，依赖行情有效性。
- 与 `mode=SHIFT` 不同：这里直接在 **价格序列** 上做 log 比，不是对中间量 SHIFT。

---

### 4.5 `vi` — `vi_t`（Volatility Index，波动）

**大白话**：先算每个 tick 相对上一 tick 的价格 **涨跌幅**，在 `std` 秒窗口里算 **样本标准差**，再在 `len` 秒窗口里对波动率做 SHIFT/SELF/AVG，最后 **×10000** 放大。

**输入字段**

| 字段 | 用途 |
|------|------|
| `field` | lastprice 或 mid |
| 逐 tick | `ret = 现价 / 上一 tick 现价`（首 tick 为 1） |

**两阶段窗口**

1. `raw_datum_`：长度 **`std` 秒**，存 ret 序列 → 算 `sample_std`
2. `datum_`：长度 **`len` 秒**，存 std → `mode` 聚合

**输出**

```
输出 = 10000 × mode( 波动率序列 )
```

**支持的 calc / pwr / mode**

| 字段 | 支持 |
|------|------|
| `field`, `mode`, `len`, `std` | 必填/常用 |
| `calc`, `pwr` | 不支持 |

**配置示例**

```json
"rb_vi_mid_SHIFT_5s_std_30s": {
    "port": "rb", "var": "vi", "field": "mid",
    "mode": "SHIFT", "len": 5, "std": 30
}
```

**注意事项**

- `is_ready` 要求 **raw 与 std 两个窗口** 都满。
- `get_val` 未 `assert(is_ready)`，但 `calc_t` 层仍会在未就绪时不发布。

---

### 4.6 `wd` — `wd_t`（Weighted Deviation，偏离量加权价）

**大白话**：当前价（last 或 mid）比 **盘口量加权均价** 高多少或低多少——价在「挂单重心」上方还是下方。

**输入字段**

| 字段 | 用途 |
|------|------|
| `field` | lastprice 或 mid |
| `bid/ask` 价量 | 量加权价 VWAP = `(ask价×ask量 + bid价×bid量) / (ask量+bid量)` |

**每 tick**

```
sample = field(md) − VWAP
```

**输出**

`mode(窗口内 sample)`。

**支持的 calc / pwr / mode**

| mode | 支持 |
|------|------|
| `SELF`, `SHIFT`, `AVG` | ✓ |
| `calc`, `pwr` | 不支持 |

**配置示例**

```json
"rb_wd_mid_AVG_3s": {
    "port": "rb", "var": "wd", "field": "mid", "mode": "AVG", "len": 3
}
```

**注意事项**

- 买卖量之和为 0 时会除零，依赖有效盘口。

---

### 4.7 `dv` — `dv_t`（Delta Volume，成交量变化率）

**大白话**：**短窗口**（`len` 秒）里成交量增加了多少，除以 **长窗口**（`3×len` 秒）里成交量增加了多少——短期放量相对长期是否更猛。

**输入字段**

| 字段 | 用途 |
|------|------|
| `volume` | 累计成交量 |

**计算公式**

```
短增量 = volume_短窗末 − volume_短窗初   // datum1_, len 秒
长增量 = volume_长窗末 − volume_长窗初   // datum2_, 3×len 秒
若长增量 > 0：输出 = 短增量 / 长增量
否则：NAN
```

固定 SHIFT 语义（`keep_extra=1`）；**无** mode/pwr/calc。

**配置示例**

```json
"rb_dv_5s": {
    "port": "rb", "var": "dv", "len": 5
}
```

**注意事项**

- 长窗未 ready 前 `is_ready=false`（看 `datum2_`）。
- 长窗成交量不变时返回 NAN。

---

### 4.8 `ov` — `ov_t`（Open interest / Volume）

**大白话**：持仓量（open interest）在窗口里变了多少，除以 **同期成交量变了多少**——每成交一手大概带来多少持仓变化。

**输入字段**

| 字段 | 用途 |
|------|------|
| `openinterest` | 持仓量 |
| `volume` | 成交量 |

**计算公式**

```
输出 = (OI_末 − OI_初) / (volume_末 − volume_初)
```

两窗口均为 `len` 秒；成交量未增加 → NAN。

**配置示例**

```json
"rb_ov_10s": {
    "port": "rb", "var": "ov", "len": 10
}
```

---

### 4.9 `do` — `do_t`（Delta Open interest）

**大白话**：短期（`len`）持仓量变化，减去长期（`3×len`）变化的 **三分之一**，再经 log-sqrt 压缩——看 OI 是否在 **短周期相对长周期异常增减**。

**输入字段**

| 字段 | 用途 |
|------|------|
| `openinterest` | 两窗口各存一份 |

**计算公式**

```
短变 = OI_短窗末 − OI_短窗初
长变 = OI_长窗末 − OI_长窗初
输出 = log_sqrt( 短变 − 长变/3 )    // 工厂固定，不可配 pwr
```

**配置示例**

```json
"rb_do_5s": {
    "port": "rb", "var": "do", "len": 5
}
```

---

### 4.10 `ts` — `ts_t`（Tick Skew，价差调整后的价格动量）

**大白话**：在窗口里看价格 **涨跌幅**（或偏离均值），再除以 **盘口 skew**（价差一半占几个 tick），让宽 spread 时的价格动量不会显得过大。

**输入字段**

| 字段 | 用途 |
|------|------|
| `field` | lastprice 或 mid |
| `bid/ask` | skew = `sqrt((mid − bid价) / ticksize)` |

**计算公式**

```
中间 = mode( 窗口内价格 )
输出 = pwr( 中间 / skew )
```

**支持的 calc / pwr / mode**

| pwr | mode |
|-----|------|
| `LINEAR`, `SQRT`, `LOG` | `SELF`, `SHIFT`, `AVG` |
| `calc` | 不支持 |

**配置示例**

```json
"rb_ts_mid_SHIFT_SQRT_2s": {
    "port": "rb", "var": "ts", "field": "mid",
    "mode": "SHIFT", "pwr": "SQRT", "len": 2
}
```

**注意事项**

- `skew` 每 tick 更新，用的是 **当前 tick** 的 spread，不是窗口平均。

---

### 4.11 `bd` — `bd_t`（Bid/Ask volume ratio）

**大白话**：买一量除以卖一量的 **比值**，看窗口内这个比值 **变了多少**（固定 SHIFT），再可选开方/取对数。

**输入字段**

| 字段 | 用途 |
|------|------|
| `bid(0).volume`, `ask(0).volume` | 每 tick：`ratio = bid_vol / ask_vol` |

**计算公式**

```
中间 = ratio_最新 − ratio_最旧    // 固定 SHIFT，不可配 mode
输出 = pwr(中间)
```

**支持的 calc / pwr / mode**

| pwr | mode |
|-----|------|
| `LINEAR`, `SQRT`, `LOG`（LOG→log-sqrt） | **固定 SHIFT**（配置 mode 无效） |

**配置示例**

```json
"i_bd_1s_LINEAR_0.8": {
    "port": "i", "var": "bd", "pwr": "LINEAR", "len": 1
}
```

（`decay` 等字段在示例 conf 里出现，**当前 parser/工厂不读取**。）

**注意事项**

- 卖一量为 0 时 ratio 无意义，依赖有效行情。

---

### 4.12 `bo` — `bo_t`（Bid-Offer spread）

**大白话**：买卖价差有几个 **最小 tick**，在窗口里看价差 **变宽还是变窄**。

**输入字段**

| 字段 | 用途 |
|------|------|
| `bid(0).price`, `ask(0).price` | `(ask − bid) / ticksize` |

**输出**

`mode(窗口内 spread_ticks)`。

**支持的 calc / pwr / mode**

| mode | 支持 |
|------|------|
| `SELF`, `SHIFT`, `AVG` | ✓ |
| `calc`, `pwr` | 不支持 |

**配置示例**

```json
"rb_bo_SHIFT_1s": {
    "port": "rb", "var": "bo", "mode": "SHIFT", "len": 1
}
```

---

## 5. 配置字段速查

| 字段 | 必填 | 说明 |
|------|------|------|
| `port` | 是 | 品种端口，映射 `symbol_list.conf` → 合约、`ticksize`、`multiplier` |
| `var` | 是 | 上表 12 种之一，决定算法类 |
| `len` | 多数必填 | 主窗口长度（**秒**），`dv`/`do` 的长窗为 **3×len** |
| `calc` | `bv`, `tv` | `DIFF`/`RATIO` 或 `TYPE`/`PXDIFF` |
| `pwr` | 视类型 | `LINEAR`/`SQRT`/`LOG`；`rel`/`do` 固定；`tv`+`TYPE` 无 pwr |
| `mode` | 视类型 | `SELF`/`SHIFT`/`AVG`；`return`/`dv`/`ov`/`do`/`bd` 固定或无效 |
| `field` | `return`,`vi`,`wd`,`ts` | `lastprice` 或 `mid` |
| `dep` | `rel` | 对冲腿端口 |
| `beta` | `rel` | 对冲系数 |
| `std` | `vi` | 波动估计子窗口（秒） |

信号名惯例：`{port}_{var}_..._{len}s`，**仅便于阅读**；改 JSON 才生效。完整校验见 [`list_signals_conf.py`](../../../examples/python/tools/list_signals_conf.py)。

示例 conf：

- [`config/signals.conf`](../../../../config/signals.conf)
- [`tests/config_fake.h`](../../../../tests/config_fake.h)
- [`config/all_vars_list.conf`](../../../../config/all_vars_list.conf)（含 `bd`、`rel`、`return` 等）

---

## 6. 与 strategy 的关系

- **本目录**：单因子 `get_val()` 的数值定义。
- **Signal Server + 策略**：`signals.conf` 定义因子 → `strategy_info.conf` 的 `signals` 段给 **系数** → `regression_t::update_signal` 加权求和 → 下单逻辑在 pricer。

详见 [上级 README §9 策略如何消费因子](../README.md#9-策略如何消费因子) 与 [pricer/strategy/README.md](../../pricer/strategy/README.md)。

---

## 7. 相关测试

| 文件 | 覆盖 |
|------|------|
| [`tests/signal/bv_test.cpp`](../../../../tests/signal/bv_test.cpp) | `bv_t` 窗口就绪、`rb_bv_DIFF_LINEAR_SHIFT_1s` 数值 |
| [`tests/signal/ss_test.cpp`](../../../../tests/signal/ss_test.cpp) | Signal Server 集成：`rb_tv_TYPE_5s`、`rb_tv_PXDIFF_5s_SQRT` 订阅与发布 |
| [`tests/utils/signal_parser_test.cpp`](../../../../tests/utils/signal_parser_test.cpp) | 配置字段解析（`get_var`、`get_len`、`get_pwr` 等） |

---

## 8. 相关文档

| 文档 | 说明 |
|------|------|
| [上级 README](../README.md) | Signal Server 架构、`calc_t`、`SUB_SIG` 本地/远程、七步示例 |
| [CONFIG.md](../../../../docs/CONFIG.md) | `signals.conf` 字段与校验 |
| [pricer/strategy/README.md](../../pricer/strategy/README.md) | `regression_t::update_signal` 系数加权 |
| [BACKTEST.md](../../../../docs/BACKTEST.md) | 路径 A/B 因子来源与 `market_update` |
| [MODULES.md](../../../../docs/MODULES.md) | Ss 术语与缩写 |
| [LEARNING.md](../../../../docs/LEARNING.md) | Phase 2 §4 / Phase 3 §9 动手顺序 |

---

## 附录：术语对照

| 术语 | 大白话 |
|------|--------|
| tick / ticksize | 合约最小报价单位；算法里常用来把价差、量纲归一 |
| spread | 卖一价 − 买一价 |
| mid | 买卖中间价 |
| SHIFT | 窗口最新 − 最旧 |
| VWAP（wd 里） | 按买一卖一 **挂单量** 加权的价格，不是成交价 |
| ready | 时间窗口填满；未 ready 时 Signal Server 不 `PUB_SIG` |
