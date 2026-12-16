# Catch2 学习指南（CATCH2）

> **本文件是 Catch2 单元测试框架的入门与语法教程**（面向 ploutus 仓库的 v1.12.2 单头文件用法）。**构建命令、标签一览、regression/bridge fixture 专节**仍以 [tests/README.md](../tests/README.md) 为权威；本文侧重「学会写 Catch 用例」与「读懂现有测试」。

ploutus 使用 **Catch2 v1.x**（默认 pin **1.12.2**），通过 `thirdparty/catch-1.12.2/catch.hpp` 单头文件引入；可执行目标 **`ut`**，CTest 注册名 **`ploutus_ut`**（标签 `unit`）。

---

## 1. Catch2 是什么

[Catch2](https://github.com/catchorg/Catch2) 是 C++ 的**单元测试 / 微基准**框架，特点：

| 特性 | 说明 |
|------|------|
| **单头文件** | v1.x 只需 `#include <catch.hpp>`，无需链接额外库 |
| **宏驱动** | `TEST_CASE`、`REQUIRE`、`SECTION` 等，写法接近自然语言 |
| **标签过滤** | 用例名后可加 `"[tag1][tag2]"`，运行时 `./ut "[tag]"` 局部执行 |
| **与 CTest 集成** | CMake `add_test` 后可用 `ctest -R ploutus_ut` |

在本仓库中，Catch 负责验证 `src/core/`、`src/adapters/` 等模块的**纯 C++ 行为**（解析、风控、策略状态机等），与 Python 联调脚本、录播 CI 冒烟（[CI_REPLAY.md](CI_REPLAY.md)）互补。

---

## 2. 版本：为何是 v1.12.2

| 项 | ploutus 现状 |
|----|--------------|
| **版本** | Catch2 **1.12.2**（v1.x 末代稳定单头） |
| **路径** | `thirdparty/catch-1.12.2/catch.hpp` |
| **获取** | `bash thirdparty/fetch-vendor.sh --catch-only` |
| **入口** | [`tests/main.cpp`](../tests/main.cpp) 定义 `CATCH_CONFIG_MAIN` |

**重要**：Catch2 **v2 起**改为多文件、CMake target 链接，宏与 CLI 有差异。阅读官方文档时务必选对版本（见 [§10 官方文档与 v1/v2 对照](#10-官方文档与-v1v2-对照)）。本仓库**不要**混用 v2 头文件或 `catch2/catch_all.hpp`。

---

## 3. 构建与运行

### 3.1 获取头文件

```bash
bash thirdparty/fetch-vendor.sh --catch-only
```

### 3.2 独立构建树 `build-ut/`（与 CI 一致，推荐）

```bash
rm -rf build-ut && mkdir -p build-ut && cd build-ut
cmake .. \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=../cmake/toolchains/centos7-devtoolset-10.cmake \
  -DPLOUTUS_USE_SYSTEM_LIBS=ON \
  -DPLOUTUS_BUILD_TESTS=ON
cmake --build . --target ut -j"$(nproc)"
ctest --output-on-failure -R ploutus_ut
```

可执行文件：`build-ut/ploutus/ut`（工作目录与 CTest 相同）。

也可在主 `build/` 树追加 `-DPLOUTUS_BUILD_TESTS=ON`，详见 [tests/README.md](../tests/README.md) §快速开始。

### 3.3 常用 CLI

在 `build-ut/ploutus/` 下：

```bash
./ut                           # 跑全部（不含 [hide] 时与 ctest 一致）
./ut "[regression]"            # 按标签过滤
./ut "[trade_server]"          # Trade Server 专集
./ut --list-tests              # 列出用例
./ut --list-tags               # 列出标签
./ut "closure test"            # 按用例名（部分匹配）
```

排错见 [TROUBLESHOOTING.md](TROUBLESHOOTING.md) §`ut` 目标不存在 / Catch2 找不到。

### 3.4 ThreadSanitizer

单独开一个构建树，编译和链接都加 `-fsanitize=thread`：

```bash
mkdir -p build-tsan && cd build-tsan
cmake .. -DCMAKE_BUILD_TYPE=RelWithDebInfo -DPLOUTUS_BUILD_TESTS=ON \
  -DCMAKE_CXX_FLAGS="-fsanitize=thread -O1 -g" \
  -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=thread -DCMAKE_SHARED_LINKER_FLAGS=-fsanitize=thread
cmake --build . --target ut -j"$(nproc)"
./ploutus/ut
```

- 已确认的误报写在 [`tests/tsan_suppressions.cpp`](../tests/tsan_suppressions.cpp) 里，TSan 构建会自动加载，不用设 `TSAN_OPTIONS`。目前只有 glibc `tzset` 一条。
- 全量用例应当 0 条 `WARNING: ThreadSanitizer`；报出来的一律按真问题查，确认是误报才往抑制文件里加，并写明原因。
- 要看哪些抑制被命中：`TSAN_OPTIONS=print_suppressions=1 ./ploutus/ut "[md_merger]"`。
- 代码里不要用 `std::atomic_thread_fence`：TSan 不建模 fence，GCC 还会报 `-Wtsan` 告警。

---

## 4. 核心语法（v1.12.2）

### 4.1 最小用例

```cpp
#include <catch.hpp>

TEST_CASE("my feature works", "[my_module]")
{
    REQUIRE(1 + 1 == 2);
}
```

- **第一个字符串**：用例描述（可部分匹配运行）。
- **第二个字符串**（可选）：标签，方括号分隔，如 `"[trade][smoke]"`。

### 4.2 断言宏

| 宏 | 行为 |
|----|------|
| `REQUIRE(expr)` | 失败则**立即终止**当前用例 |
| `CHECK(expr)` | 失败则记录，**继续**执行 |
| `REQUIRE_FALSE(expr)` | 要求为假 |
| `REQUIRE_THROWS(expr)` | 要求抛异常 |
| `REQUIRE_NOTHROW(expr)` | 要求不抛异常 |

浮点比较（本仓库常用）：

```cpp
REQUIRE(value == Approx(3.14).epsilon(0.001));
```

### 4.3 SECTION（同用例内多场景）

```cpp
TEST_CASE("parser edge cases", "[parser]")
{
    SECTION("empty input") { REQUIRE(parse("") == default_val); }
    SECTION("valid json")  { REQUIRE(parse(R"({"a":1})").a == 1); }
}
```

每个 `SECTION` 独立运行一遍 fixture 初始化（适合表驱动式分支，无需拆成多个 `TEST_CASE`）。

### 4.4 标签约定（ploutus）

与 [tests/README.md](../tests/README.md) §Catch2 标签一览 对齐：

- **模块**：`[trade_server]`、`[bridge]`、`[ss]`、`[logger]`
- **场景**：`[regression]`、`[smoke]`、`[risk]`、`[stop]`
- **隐藏/性能**：`[hide][perf]` — 默认全量 `ploutus_ut` 可跳过，避免拖慢 CI

---

## 5. 本仓库目录布局

测试源码按**被测模块分子目录**（非扁平堆在 `tests/` 根下）：

| 目录 | 职责 | 示例 |
|------|------|------|
| *(根)* | Catch 入口、共享 fake | `main.cpp`、`config_fake.h` |
| `time/` | 交易日历、时钟区间 | `time_test.cpp` |
| `core/` | 闭包、无锁队列、logger | `closure_test.cpp`、`logger_test.cpp` |
| `trade/` | TD、`trade_server_t`、持仓 | `trade_server_test.cpp` |
| `md/` | 行情 fake 与适配 | `md_test.cpp` |
| `signal/` | Signal Server、BV 因子 | `ss_test.cpp` |
| `strategy/` | 策略执行、regression 冒烟 | `regression_smoke_test.cpp` |
| `bridge/` | 回测 bridge 包装 | `bridge_regression_smoke_test.cpp` 等 4 个源文件（**14** 例） |
| `utils/` | JSON 配置解析 | `symbol_parser_test.cpp` |
| `middleware/` | ZMQ/AMQP（条件编入） | `zmq/msg_t_test.cpp` |
| `adapters/` | CTP/REM tick 映射（条件编入） | `ctp_md_mapping_test.cpp` |

**新增用例**：文件放入对应子目录，并在 [`tests/CMakeLists.txt`](../tests/CMakeLists.txt) 的 `_ut_srcs` 中注册。

---

## 6. Fixture 与假对象

ploutus 单测**不依赖** Catch 内置 `TEST_CASE_METHOD` 类 fixture 为主，而是复用仓库内 **fake / helper**（与业务 `sender_i` / `receptor_i` 模型一致）。

### 6.1 配置注入：`config_fake.h`

```cpp
#include "config_fake.h"

TEST_CASE("...", "[...]")
{
    fake::config_t::init_conf();           // 注入 risk/symbol/signal/strategy（含 regression.smoke）
    // fake::config_t::init_conf_zero_risk();  // max_size/max_net_size 置 0，供 Ts 拒单测试
}
```

`init_conf()` 通过临时 JSON 文件调用 `conf_t::add`，避免依赖仓库外绝对路径。

### 6.2 策略 regression：`regression_fixture.h`

| 符号 | 作用 |
|------|------|
| `regression_ss_fake_t` | 模拟 Ss：`set_signal` / `update_md`、订阅 ACK |
| `session_exchange_ns(h,m,s)` | 构造交易所纳秒时间戳 |
| `fill_native_md` / `fill_pb_md` | 填充 `market_data_t` |

配合 [`strategy/td_fake.*`](../tests/strategy/td_fake.h) 的 `fake_td_t::dequeue(place_order_t)` 断言是否发单。

### 6.3 假柜台层次

| 组件 | 路径 | 适用 |
|------|------|------|
| 通用 TD fake | `trade/td_fake.*` | TD 抽象、`trade_server_test` 以外 |
| 策略 TD fake | `strategy/td_fake.*` | `regression_t` |
| 内联 recording TD | `trade_server_test.cpp` | 仅记录发单/撤单/查询 |

### 6.4 FakeIt（可选）

[`tests/fakeit.hpp`](../tests/fakeit.hpp) 可用于 GCC/Clang 下的接口 mock；多数用例 prefer 手写 fake（与 Protobuf / `msg_t` 路径一致）。

---

## 7. 最小可编译模板

复制以下骨架到 `tests/<module>/my_feature_test.cpp`，并在 `CMakeLists.txt` 追加文件名。

```cpp
/*
 * Smoke / unit tests for my_feature_t.
 */

#include "config_fake.h"   // 若需 conf_t；纯工具类可省略

#include <ploutus/.../my_feature_t.h>
#include <catch.hpp>
#include <memory>

using namespace ploutus::...;

TEST_CASE("my_feature default construct", "[my_module][smoke]")
{
    // fake::config_t::init_conf();  // 按需

    my_feature_t obj;
    REQUIRE(obj.is_valid());
}

TEST_CASE("my_feature rejects bad input", "[my_module]")
{
    REQUIRE_THROWS(my_feature_t::parse("not-json"));
}
```

构建验证：

```bash
cmake --build build-ut --target ut -j"$(nproc)"
cd build-ut/ploutus && ./ut "[my_module]"
```

---

## 8. 读本仓库测试的推荐顺序

结合 [LEARNING.md](LEARNING.md) Phase 6，建议按**由简到繁**阅读现有 `.cpp`：

| 顺序 | 文件 | 学到什么 |
|------|------|----------|
| 1 | [`tests/core/closure_test.cpp`](../tests/core/closure_test.cpp) | 最简 `TEST_CASE` + `REQUIRE`，无 fixture |
| 2 | [`tests/utils/symbol_parser_test.cpp`](../tests/utils/symbol_parser_test.cpp) | 解析器、多 `SECTION`、配置字符串 |
| 3 | [`tests/trade/trade_server_test.cpp`](../tests/trade/trade_server_test.cpp) | `config_fake` + 内联 `recording_td_t` + 标签 `[trade_server]` |
| 4 | [`tests/strategy/regression_smoke_test.cpp`](../tests/strategy/regression_smoke_test.cpp) | `regression_fixture`、驱动 tick、`fake_td_t::dequeue` |
| 5 | [`tests/backtest/`](../tests/backtest/) | bridge 与 strategy 两套 `regression_t` 的区别（**14** 例） |

**两套 regression 勿混淆**：

- `ploutus::pricer::strategy::regression_t` — 实盘/因子链路策略核心
- `ploutus::bridge::regression_host_t` — 回测薄包装（`feed` / `get_pnl` / `spit`）

专节表格见 [tests/README.md](../tests/README.md#regression--bridge-专节)。

---

## 9. 常见模式速查

### 9.1 驱动消息流（策略 / Ss）

```cpp
ss.set_signal("rb_bv_DIFF_LINEAR_SHIFT_1s", 100.0, signal_ns);
strategy.recv(msg_t{msg_t::PUB_SIG, nullptr});
ss.update_md("rb", 3200.0, 3210.0, md_ns);  // md 时间戳宜晚于 signal
strategy.recv(msg_t{msg_t::PUB_MKT, nullptr});

place_order_t place;
REQUIRE(td->dequeue(place));
REQUIRE(place.volume() > 0);
```

### 9.2 断言「不应发单」

```cpp
place_order_t place;
REQUIRE_FALSE(td->dequeue(place));
```

### 9.3 条件编译用例

ZMQ/AMQP/CTP/REM 相关源文件在 `tests/CMakeLists.txt` 中按 `if(TARGET …)` 追加；本地未开对应选项时，这些用例**不存在于** `ut` 二进制中（非失败）。

### 9.4 性能 / 长用例

加标签 `[hide][perf]`，避免默认 `ctest -R ploutus_ut` 执行。需要时手动：`./ut "[perf]"`。

---

## 10. 官方文档与 v1/v2 对照

| 资源 | 链接 | 说明 |
|------|------|------|
| **Catch2 v1.x 文档（只读归档）** | [v1.x Read the Docs](https://catch2.readthedocs.io/v1.12.0/) | 与 1.12.2 API 一致；**写 ploutus 测试时优先看此版** |
| **Catch2 v2 迁移说明** | [GitHub: v2.md](https://github.com/catchorg/Catch2/blob/devel/docs/migrate-v1-to-v2.md) | 了解 v2 差异；**勿按 v2 写法改本仓库** |
| **Catch2 当前主分支（v3）** | [GitHub: catchorg/Catch2](https://github.com/catchorg/Catch2) | 新特性与 CMake 集成；与 ploutus 无关，仅供对比 |

v1 → v2 常见差异（本仓库仍用 v1）：

- 头文件：`catch.hpp` → 拆分多文件 / `catch2/catch_all.hpp`
- 主函数：`CATCH_CONFIG_MAIN` 仍类似，但链接方式不同
- 部分宏更名或行为微调；标签、过滤 CLI **概念相同**

---

## 11. 学习路径（Catch 专项）

与 [LEARNING.md](LEARNING.md) Phase 6 衔接：

| 步骤 | 行动 | 验收 |
|------|------|------|
| **A** | 读本文 §1–4，跑通 `build-ut` + `ctest -R ploutus_ut` | 全绿或知悉条件编译跳过项 |
| **B** | 读 `closure_test.cpp`，改一个无害 `REQUIRE` 看失败输出 | 理解 Catch 失败报告格式 |
| **C** | `./ut --list-tags`，跑 `./ut "[smoke]"` | 熟悉标签过滤 |
| **D** | 跟读 `trade_server_test.cpp` + [TRADE_SERVER.md](TRADE_SERVER.md) | 能解释 local_id 映射用例 |
| **E** | 跟读 `regression_smoke_test.cpp` + [tests/README.md](../tests/README.md) regression 专节 | 能解释 `drive_take_tick` 时序 |
| **F** | 用 §7 模板加一个 `[my_module][smoke]` 用例（或扩展现有文件） | `./ut "[my_module]"` 通过 |
| **G** | 贡献前：`./ut` 或 `ctest -R ploutus_ut` + [CONTRIBUTING.md](CONTRIBUTING.md) | PR 不破坏 CI 单测步骤 |

**运维向**（标签表、CI 矩阵、用例计数）：始终查 [tests/README.md](../tests/README.md)，不在此重复长表。

---

## 12. 相关文档

| 文档 | 关系 |
|------|------|
| [tests/README.md](../tests/README.md) | **单测权威**：构建、`ploutus_ut`、标签、fixture 专节、添加约定 |
| [LEARNING.md](LEARNING.md) Phase 6 | 仓库整体学习路径中的单测阶段 |
| [CONTRIBUTING.md](CONTRIBUTING.md) | 提交前测试与目录约定 |
| [TRADE_SERVER.md](TRADE_SERVER.md) | `trade_server_t` 行为 ↔ `[trade_server]` 用例 |
| [BACKTEST.md](BACKTEST.md) §13 | bridge / 策略冒烟与 CI |
| [TROUBLESHOOTING.md](TROUBLESHOOTING.md) | Catch 头缺失、`ut` 未构建 |
