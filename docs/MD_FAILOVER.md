# 多路行情主备（md_merger_t）

实盘时同一合约可以同时接多路行情（例如两个 CTP 行情前置，或 CTP 加另一家柜台）。`md_merger_t` 把多路合成一路：**每个 tick 用最先到达的那一路，其余路送来的同一 tick 丢弃**。

任何一路断线、卡住或变慢，其他路的 tick 自然就成了「最先到达的那条」。所以主备切换不需要判定，也没有空窗；故障的那一路恢复后，自动重新参与竞争（FTDC 行情模板在重新登录后把断线前订阅的合约重新订阅一遍，见「局限」最后一条）。

代码：`src/core/exchange/md_merger_t.h`、`md_merger_t.cpp`；测试：`tests/md/md_merger_test.cpp`。

## 怎么接

`md_merger_t` 本身就是一个行情源（`sender_i`），放在原来行情接口的位置即可，Ss 和策略都不用改：

```cpp
auto md_a = std::make_shared<ctp::md_exchange_t>(front_a, broker, user, password);
auto md_b = std::make_shared<ctp::md_exchange_t>(front_b, broker, user, password);
auto md = std::make_shared<ploutus::exchange::md_merger_t>(
    std::vector<ploutus::exchange::md_merger_t::source_t>{ { "ctp_a", md_a }, { "ctp_b", md_b } });

auto ss = signal_server_t::new_signal_server(md);   // 之后与单路行情完全一样
```

名字只用于日志和统计。

Python 端用 `mkt.MdMerger`，参数是行情对象列表，或 `(名字, 行情对象)` 列表；四个阈值都是可选的毫秒数，不传就用默认值：

```python
from ploutus import mkt

md_a = mkt.Md(front_a, broker, user, password)   # 任意 mkt.Market 子类都行
md_b = mkt.Md(front_b, broker, user, password)
md = mkt.MdMerger([("ctp_a", md_a), ("ctp_b", md_b)], silence_alarm_ms=3000)
ss = mkt.Ss(md)
print(md.stats())       # 每路统计，字段同 C++ 的 source_stats_t
```

## 怎么判断「同一个 tick」和「新旧」

| 问题 | 做法 | 原因 |
|---|---|---|
| 是不是同一个 tick | 日内时刻（毫秒）+ 累计成交量 + 最新价 + 买一价量 + 卖一价量 都相同 | 这些字段各家柜台都有；**不比日期**，因为各柜台夜盘的 ActionDay / TradingDay 口径不一，同一个 tick 日期可能差一天 |
| 是不是旧 tick | 同一交易日内累计成交量不会回退；成交量相同时日内时刻不会回退。累计成交量取 `total_volume`，没填就取 `volume`（FTDC、大商所 L2 的 `volume` 本身就是累计量；sipui / remd 和回放样例的 `volume` 是单笔量） | 落后的那一路送来的已过时 tick 直接丢弃，下游看到的始终有序 |
| 跨夜、跨交易日 | 时刻按「交易日时钟」排序：前一天 18:00 记为 0，夜盘在前、日盘在后；时钟回退超过 4 小时视为新交易日 | 夜盘跨午夜仍算同一交易日；新交易日成交量从头算，不能当成旧 tick |
| 同一秒内多个快照（如郑商所只有秒级时间） | 成交量和时刻都相同但盘口不同，按不同 tick 下发 | 只看时刻和成交量会把盘口变化吞掉 |
| 逐笔委托 / 逐笔成交 | 按 `seq_num` 去重；没有序号时固定用一路，该路断流后换到另一路 | 逐笔数据没有累计成交量可比 |

## 防故障的几道保护

| 情况 | 处理 | 选项（`options_t`） |
|---|---|---|
| 某一路断流（其他路仍有行情） | E 日志 `source silent`；恢复后 W 日志 `source recovered`。休市、午休时各路都没行情，不报 | `silence_alarm`，默认 5 秒 |
| 某一路明显落后 | W 日志 `source lagging`，每路每分钟最多一条 | `lag_alarm`，默认 1 秒 |
| 时间戳离谱的坏数据 | 交易所时间和本机时间相差太大的 tick 丢弃，W 日志 `tick time far from local clock`。每个订阅的第一条不检查（订阅时柜台常补发上一时段的快照） | `max_clock_skew`，默认 30 分钟；回放历史行情时设为 0 |
| 坏数据把基准「抬高」，正常 tick 都被当成旧的 | 只收到旧 tick、且这么久没有下发任何 tick 时，重置基准恢复下发，E 日志 `reset baseline` | `stall_reset`，默认 10 秒 |
| 某一路不支持某合约 | 只要有一路接受订阅就回 ACK 接受，W 日志提示这一路无法备份该合约；全部拒绝才回拒绝 | — |

`stats()` 返回各路统计：最先送达并下发的条数、被去重的条数、过期条数、被拒条数、平均落后毫秒数、是否处于断流告警、距上一条 tick 的毫秒数。可以定时打印，或者接到监控里。

## 订阅语义

与 FTDC 行情接口一致：

- `SUB_MKT`：第一次订阅某合约时向每一路各订阅一次，第一路接受时回 `ACK_MKT`。同一合约再订阅不会重复向各路发起。
- `UNS_MKT`：退掉该 receptor 的全部订阅，回 `AKU_MKT`；某合约没人订阅了才向各路退订。

## 线程与顺序

- 各路行情在各自的线程上回调。同一订阅的判定和下发在一把锁内完成，下游收到的 tick 严格有序、不重复。
- 合并器持锁时只会调用下游 receptor，不会反过来等行情源，不会和 Ss、策略锁互相等待。
- 每条 tick 额外的开销是：一次加锁，加上和最近 64 条下发记录逐一比对。

## 局限

- 各路必须是**同一交易所的同一份行情**，口径一致（价格、成交量含义相同）。把不同口径的数据（例如一路是快照、一路是逐笔合成的快照）合在一起，去重会失效。
- 只看日内时刻，所以要求各路时间戳的时分秒一致；只是日期不同没关系。
- 「谁先到用谁」的意思是，如果某一路送来的是错的但最先到，下游拿到的就是错的。合并器只防时间戳离谱和成交量离谱这两类坏数据，不校验价格本身。
- 断线的那一路要靠行情 API 自己重连、重新登录，模板才会重新订阅。CTP / USTP 的行情 API 会自动重连；XTP / REM 的行情 API 不会，那一路断线后要重启进程才恢复（其他路照常）。行情没有像交易那样的连接状态推送，断流只能从 `source silent` 日志看出来。
