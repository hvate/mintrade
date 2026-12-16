# monitor — 监控与告警

> **权威范围**：告警中心 `alert_center_t`、告警码、出口（sink）和节流规则。系统里各组件在哪里报告警见 [docs/ARCHITECTURE.md § 对账与告警](../../../docs/ARCHITECTURE.md#对账与告警)。

进程里需要人处理的事件（柜台断线、停止交易、对账不一致、行情源切换、策略止损……）都报到进程内唯一的 [`alert_center_t`](alert_center_t.h)，由登记的出口送出去。默认只有日志出口；实盘入口设了 `PLOUTUS_ALERT_FILE` 时再加一个 JSONL 文件出口，给外部监控程序 `tail`。

```cpp
#include <ploutus/monitor/alert_center_t.h>

using namespace ploutus::monitor;
raise_alert(severity_t::critical, "ts:acct1", "td_disconnected", "Td not logged in, new orders rejected");

// 另加一个出口（实盘入口里由 install_alert_file_from_env() 做）
alert_center_t::instance().add_sink(std::make_shared<jsonl_alert_sink_t>("alerts.jsonl"));
```

---

## 一条告警

| 字段 | 说明 |
|------|------|
| `severity` | `info`（状态恢复）、`warning`（需要关注，系统仍在正常处理）、`critical`（需要人马上处理） |
| `source` | 报告方：`ts:<账户名>`、`md:<行情前置>`、`md_merger`、`strategy:<策略名>` |
| `code` | 机器可读的类别，见下表 |
| `message` | 给人看的说明（英文短句 + `key=value`） |
| `time_ns` | 本地墙钟时间（epoch 纳秒） |
| `suppressed` | 这条之前在节流窗口里被省掉的同类条数 |

**节流**：同一 `source` + `code` 在窗口（默认 5 秒，`set_throttle` 可改，0 不节流）内只送一次，下一条送出的带上省掉的条数。行情抖动、反复重连时不刷屏。

**最近告警**：`recent()` 返回最近送出的 256 条（旧的在前），`raised()` / `throttled()` 为累计条数。

**线程**：`raise` 可在任意线程调用，出口在调用线程上同步执行，持告警中心的锁（多个线程同时报时出口看到的是串行调用）。告警只在状态变化时报（断线那一刻、对账从对上变成对不上那一次），不在每笔单或每个 tick 上报，不进热路径。出口只做写日志、追加文件这类短操作，不得回调报告方。

---

## 出口

| 出口 | 说明 |
|------|------|
| `log_alert_sink_t` | 默认登记。`critical` 用 `PLOUTUS_LOGC`（文件 + 控制台），`warning` 用 `LOGW`，`info` 用 `LOGI`；行首 `[alert] CRITICAL source=… code=… suppressed=…` |
| `jsonl_alert_sink_t(path)` | 每条一行 JSON 追加到文件，写完 `fflush`（不 `fsync`）；字段同上表。打不开文件时构造抛 `std::runtime_error` |

自定义出口实现 `alert_sink_i::on_alert(const alert_t&)`，用 `add_sink` 登记。`clear_sinks()` 连默认的日志出口一起去掉（测试用）。

---

## 告警码

| source | code | 级别 | 什么时候 |
|--------|------|------|----------|
| `ts:<账户>` | `td_disconnected` | critical | 柜台连接变成非 `LOGGED_IN`，新单拒 `TD_DISCONNECTED` |
| | `td_logged_in` | info | 重新登录，恢复接单 |
| | `trading_halted` | critical | 停止交易（`halt_trading` 或当日亏损熔断），只接受平仓 |
| | `trading_resumed` | info | `resume_trading` |
| | `request_outcome_unknown` | warning | 发单 / 撤单时 Td 抛异常，结果未知，转查单核对 |
| | `order_report_inconsistent` | warning | 终态回报和账本对不上，订单和保证金保留待核对 |
| | `order_unresolved` | critical | 待核对订单约 1 分钟（20 次查单）还没对上，要人工确认后 `force_complete_order` |
| | `margin_mismatch` / `margin_mismatch_cleared` | warning / info | 资金对账：账本保证金和柜台连续两次超差 / 恢复 |
| | `headroom_shortfall` / `headroom_shortfall_cleared` | warning / info | 资金对账：本地余量连续两次超过柜台可用 / 恢复 |
| | `position_mismatch` / `position_mismatch_cleared` | critical / info | 持仓对账：有合约多头或空头手数连续两次和柜台对不上 / 全部对上 |
| | `recovery_mismatch` | critical | 重启接管：没有挂单快照无法核对，或流水里的单和柜台对不上，没接管 |
| | `journal_open_failed` | critical | 订单流水打不开（含等不到柜台交易日），重启接管不可用 |
| `md:<前置>` | `md_disconnected` | warning | 行情前置断线，等 API 自动重连 |
| | `md_reconnected` | info | 断线后重新登录，开始补订 |
| | `md_login_failed` | critical | 行情登录没成（被拒、请求没发出去、10 秒没应答），说明带 `cause` 和几毫秒后重试 |
| | `md_login_gave_up` | critical | 行情登录重试 3 次还不成，这条连接上不再重发：等 API 重连或人工重启 |
| | `md_resubscribe_failed` | critical | 断线前订上的合约补订失败，这个合约收不到 tick |
| `md_merger` | `md_source_silent` / `md_source_recovered` | warning / info | 多路行情里某一路静默（由其他路顶上）/ 恢复 |
| | `md_subscribe_rejected` | critical | 所有行情源都拒绝了一个订阅 |
| `strategy:<策略名>` | `strategy_queue_full` | warning | 策略事件队列满，行情和回报的生产者在等策略线程（按第 1、2、4、8… 次报） |
| | `strategy_max_loss` | critical | 策略触及 `max_loss`，进入 STOPPED |
| | `strategy_unrealized_max_loss` | warning | 策略触及 `unrealized_max_loss`，暂停到 `resume_time` |

Ts 的来源名默认 `ts`；`open_daily_journal(dir, account, …)` 没设过时自动用 `ts:<account>`，实盘入口按账户名调 `set_alert_source("ts:<账户名>")`。

---

## 相关

- 实盘入口：[`demo_common.hpp`](../../examples/cpp/demo_common.hpp) `install_alert_file_from_env()`，环境变量 `PLOUTUS_ALERT_FILE`。
- 账户状态视图（对账告警是否仍在报警）：`trade_server_t::account_state()`，见 [docs/TRADE_SERVER.md § 账户状态视图](../../../docs/TRADE_SERVER.md#账户状态视图)。
