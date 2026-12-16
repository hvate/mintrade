# runtime：执行器与统一关停

运行时层管理各组件的后台线程：谁起线程、按什么顺序停、在哪个线程上 join。

| 文件 | 内容 |
|------|------|
| [`actor_t.h`](actor_t.h) | 单工作线程执行器：命令队列（双缓冲批处理）+ 命名定时任务。Ts 用一个跑全部业务，FAST 模式用一个跑延迟下单 |
| [`engine_t.h`](engine_t.h) | 登记 Md / Td / Ss / Ts / 策略，`shutdown()` 按依赖顺序关停并 join 线程 |
| [`../interface/lifecycle_i.h`](../interface/lifecycle_i.h) | `shutdown()` 接口：有后台线程的组件实现它 |

## 为什么需要

各组件各起各的线程：Ts 工作线程、FAST 延迟下单线程、FTDC 行情订阅线程和分发线程池、Ss 多线程分发池、柜台 SDK 回调线程。以前没有统一的关停，`main` 返回时这些线程可能还在跑：

1. 回放结束、`main` 返回时，Ts 队列里还排着策略的下单。
2. 这些命令持有策略的 `order_handler`，后者又持有 Ts 的最后一个句柄，于是 Ts 在自己的工作线程上析构，`actor_t::stop()` 只能 detach。
3. 工作线程继续下单，而进程已经在析构全局配置（`symbol_parser_t`、Json），偶发段错误。

`engine_t` 在 `main` 返回前、在调用线程上把这些线程全部停掉并 join。

## 关停顺序

`engine_t::role_t` 的声明顺序就是关停顺序，同一角色内按登记的反序：

| 顺序 | 角色 | 停掉什么 | 为什么在这里 |
|------|------|----------|--------------|
| 1 | `strategy` | 策略不再处理行情和回报、不再下单撤单；FAST 排着的延迟单作废 | 先切断新单的来源 |
| 2 | `md` | 行情不再推送：回放的 `run` 返回，FTDC 停订阅线程、释放 SDK、停分发线程池，合并器停各路源 | 之后没有行情进 Ss 和策略 |
| 3 | `signal` | Ss 的因子分发节点不再分发，多线程分发池 join，新订阅忽略 | 行情已停，因子线程可以收 |
| 4 | `trade` | Ts 处理完已排队的命令后 join 工作线程，之后的新单丢弃并记 ERROR | 上游都停了，队列不会再长 |
| 5 | `td` | 柜台 SDK 释放，之后的请求丢弃 | Ts 停了，不会再有请求发到柜台 |

`shutdown()` 不平仓、不撤单。需要的话在这之前自己做（如 `Ts::halt_trading()` 并等撤单回报），再 `wait_idle()`。

## 用法

C++（见 [`demo_live_trading_system.cpp`](../../examples/cpp/live/demo_live_trading_system.cpp)）：

```cpp
engine_t engine;   // 先于组件声明：提前 return 时析构兜底关停
auto md = engine.add(engine_t::role_t::md, std::make_shared<md_replayer_t>(files), "md_replayer");
auto td = engine.add(engine_t::role_t::td, std::make_shared<td_rander_t>(seed, pass_rate), "td_rander");
auto ss = engine.add(engine_t::role_t::signal, signal_server_t::new_signal_server(md, false), "ss");
auto ts = engine.add(engine_t::role_t::trade, trade_server_t::new_trade_server(td), "ts");
auto strat = engine.add(engine_t::role_t::strategy,
                        regression_t::new_strategy(name, day, ts, ss), name);
strat->start();
md->run(0);
ts->wait_idle();   // 排队的单和回报处理完，汇总才完整
engine.shutdown();
```

Python（见 [`run_factor_replay.py`](../../examples/python/backtest/run_factor_replay.py)）：

```python
engine = mkt.Engine()
td = engine.add_td(mkt.TdRander(pass_rate=1.0))
md = engine.add_md(mkt.MdReplayer([tick_file]))
ss = engine.add_ss(mkt.Ss(md, multithread=False))
ts = engine.add_ts(mkt.Ts(td))
strat = engine.add_strategy(prc.Strategy(name, day, ts, ss))
strat.start()
md.run(0)
ts.wait_idle()
engine.shutdown()   # 忘了调时，对象释放或解释器退出（atexit）时兜底
```

## actor_t：命令队列

Ts 的“交易命令队列”就是 `actor_t` 的 mailbox：策略线程、柜台回调线程、行情线程只投递，所有状态都在一个工作线程上改，所以 Ts 内部没有业务锁。架构上的位置见 [docs/ARCHITECTURE.md](../../../docs/ARCHITECTURE.md)。

- **双缓冲批处理**：mailbox 是两个 `std::vector`。投递方持锁 `push_back`；工作线程一次加锁把整批换出来，放锁后逐个执行，执行完清空留着容量。稳态下队列本身不分配内存，一批任务只加一次锁。
- **只在需要时唤醒**：投递时工作线程正忙就不 `notify`，只有它睡在条件变量上才 `notify_one`，省掉忙时每条命令一次 futex 系统调用。
- **顺序**：按投递时取到锁的先后执行（全局 FIFO，同一线程投递的保持先后）。到期的定时任务按到期时间排在这一批 mailbox 任务前面。
- **`wait_idle()`**：用单独的条件变量，只在有人等时由工作线程通知，不打扰投递方。
- 任务抛异常记 ERROR，不影响后面的任务；任务对象执行完立即释放，它持有的句柄不会拖到下一批。

## 约定

- `engine_t::add` 原样返回组件；实现 `lifecycle_i` 的组件在 `shutdown()` 时被停掉，其余（如 `td_rander_t`）只持有引用，关停结束后按登记反序释放。
- `shutdown()` 只有第一次干活，之后（包括别的线程同时调用）立即返回；某个组件抛异常时记 ERROR，继续停其余组件；关停开始后再 `add` 抛 `std::logic_error`。
- 不得在被登记组件自己的线程上调用（如策略回调里）。Ts 在自己的工作线程上被要求关停时抛 `std::logic_error`。
- 析构时没关停过就先关停。

## 已知缺口

- `SUB_SYM` 的行情订阅直接挂在 Md 上（local 时经 `md_cacher`），不经过 Ss 的分发节点，由 Md 关停来停。
