# Disruptor-cpp（随仓库携带）

- 上游：https://github.com/Abc-Arbitrage/Disruptor-cpp
- 版本：commit `7d5b3c232a2209a3b7cb1d879b50f8aac398ac19`（2026-07-14）
- 许可：Apache License 2.0，见 `LICENCE.txt`；上游说明见 `README.md`
- 只带了库本体 `Disruptor/`，没带上游的测试、性能测试、googletest 和 MSVC 工程。
- 构建：`cmake/PloutusThirdparty.cmake` 的 `ploutus_add_bundled_disruptor()` 把 `Disruptor/*.cpp`（不含 Windows / macOS 的
  ThreadHelper）编成静态库 `disruptor::disruptor`，SYSTEM include、`-w`。`Disruptor/CMakeLists.txt` 是上游原样，本工程不用。
- 用在哪：`src/core/pricer/strategy/strategy_engine_t.cpp`（策略事件队列：多生产者 RingBuffer + SequenceBarrier）。

## 本地改动

上游依赖 Boost（thread / chrono / date_time / algorithm / config），这里全部换成标准库，不给工程加链接依赖：

| 文件 | 改动 |
|------|------|
| `BuildConfig.h`、`stdafx.h` | 去掉 `<boost/config.hpp>`；`BOOST_MSVC` 改判 `_MSC_VER` |
| `BlockingWaitStrategy.*`、`LiteBlockingWaitStrategy.*`、`TimeoutBlockingWaitStrategy.*`、`LiteTimeoutBlockingWaitStrategy.*` | `boost::recursive_mutex` / `condition_variable_any` / `unique_lock` / `chrono` / `cv_status` 换成 `std::` 对应物 |
| `SpinWaitWaitStrategy.h` | `<boost/thread.hpp>` 换成 `<thread>` |
| `RoundRobinThreadAffinedTaskScheduler.*` | `boost::thread` 换成 `std::thread`；停止时 `timed_join(10s)` 改为 `join()` |
| `TypeInfo.cpp` | `boost::algorithm::replace_all_copy` / `boost::split` 换成 `std::string` 的 find / rfind |
| `TypeInfo.h` | `std::hash<TypeInfo>` 去掉 C++17 已弃用的 `std::unary_function` 基类 |
| `PhasedBackoffWaitStrategy.cpp` | 补 `#include "ISequence.h"`（上游缺这个 include，GCC 10 下报 ISequence 不完整类型） |

升级上游时按上表重做这些改动，再用 `-std=c++17 -Wall -Wextra` 单独编一遍全部 `.cpp` 确认没有告警。
