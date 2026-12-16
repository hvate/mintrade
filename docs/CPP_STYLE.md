# C++ 排版与注释规范

本仓库 `src/` 与 `tests/` 下的 C++ 代码遵循统一排版。**第三方 vendor SDK 不在范围内**，不要对其运行格式化脚本或要求版权头。

## 排除范围（第三方 SDK — 不管）

- `thirdparty/**`
- `src/adapters/*/v*/include/**`（如 CTP `v6.3.15/include/`）
- `src/adapters/*/x1v*/include/**`、`l2v*/include/**`
- `src/adapters/sipui/sipui_*/**`
- `tests/fakeit.hpp`
- vendor 自带的 `sample.cpp` 等示例源

**要**遵守规范的是业务代码，例如 `src/adapters/ctp/md_exchange_t.h`、`td_exchange_t.cpp`——它们只是 *使用* SDK，本身不是 SDK。

排除逻辑实现在 [`scripts/cpp_format_common.py`](../scripts/cpp_format_common.py) 的 `should_skip()` / `is_vendor_sdk()`。

## 规范索引

| 文档 | 内容 |
|------|------|
| [`docs/LOGGING.md`](LOGGING.md) | 日志格式与级别 |

## 头文件

```cpp
/*
 * 2026 Hvate
 * All rights reserved.
 *
 * md_mapping_t — 柜台字段与 protobuf 之间的映射（可单测，无需链 vendor SDK）。
 */
#ifndef __CTP_MD_MAPPING_T__
#define __CTP_MD_MAPPING_T__
```

- 所有业务 `.h` / `.hpp` 必须有版权块 + 职责描述。
- `*/` 后**不要空行**。
- 业务 `.cpp` 与单测也写版权块，描述写成「`类名` 实现 — 要点」或「`xxx_test` — 测什么」。

## 注释

一律中文；标识符、命令、格式串（如 `"HH:MM:SS"`）照原样写。按位置分三种，不混用：

| 位置 | 写法 |
|------|------|
| 头文件里函数、类型的声明（公开、私有、模板头文件里带函数体的都算） | `src/core/` 下用 `/* ... */`，其余目录用 `/** ... */`；写在声明上一行 |
| `.cpp`（含函数定义上方、匿名 namespace）、任何函数体内 | `//`，写在代码上一行 |
| 成员变量、枚举值的简短说明 | 行尾 `//`，同一类里对齐 |
| 分节标记、「以下…」分组说明 | `// ---- 标题 ----`、`// 以下只在工作线程执行` |

```cpp
// ✅（src/core 下）
/* 时刻落在某个强平窗口里。 */
bool is_force_close(uint64_t nano_time) const;

/*
 * 设时段，按给定的强平时刻建强平窗口。
 * @param force_flat_time    强平时刻 "HH:MM[:SS]"
 * @param force_flat_seconds 强平时刻之前提前多少秒
 */
void set_trading_hours(...);

uint64_t start_;  // 起点钟点（纳秒）

// 强平时刻落在两个相接时段的分界上时取收盘较早的那段
for (...)

// ❌
/* 函数体里的块注释 */
// Classify a config session into day vs night buckets   ← 英文
/*
 * @param hours  ← 形参已改名为 trading_hours，注释没跟上
*/                ← 收尾的 */ 要和上面的 * 对齐
```

- 一句话的接口注释写成单行 `/* ... */`（src/core 外是 `/** ... */`）；多行时首尾各占一行，中间每行以 ` * ` 开头。
- `@param` 的名字必须和形参一致，只给需要解释的参数写；有返回值约定时用 `@return`。
- 写「是什么 / 为什么 / 有什么约束」，不复述代码；不留注释掉的代码，改了行为要同步改注释。
- 块注释只用在文件头和头文件里的声明注释上，别处一律 `//`。范本：`src/core/time/`。
- 函数说明写在头文件声明处；`.cpp` 里的定义上方只补实现细节，不重复接口说明。
- `python3 scripts/format-comments.py` 按上表统一（`--check` 只报告，`check-cpp-format.py` 也会查）：
  头文件声明层紧贴函数 / 类型的 `//` 改成声明注释，`src/core/` 下的 `/** */` 改成 `/* */`、其余目录的 `/* */` 改成 `/** */`，
  `.cpp` 和函数体里的块注释改成 `//`；块首尾各占一行、收尾 `*/` 与 ` * ` 对齐，只有一行内容的收成单行。
  用 `/* */` 的目录由脚本里的 `PLAIN_DOC_DIRS` 决定。

## 构造函数成员初始化列表

续行以 `:` 开头的 init-list，相对上一行构造函数声明符（以 `)` 结尾）多缩进 **恰好 2 空格**。多行续行（不以 `:` 开头）对齐到 `colon_indent + 2`（与 `: ` 后第一个成员同列）。勿与继承（`: public` 等）混淆。范本：`src/core/pricer/bar_t.cpp`、`src/core/db/filesys/journal_t.cpp`。

## 指针 / 引用附着（`Type&` / `Type*`）

`&` 与 `*` 紧贴类型名（左对齐），变量名（若有）前保留一个空格：

```cpp
// ✅
void recv(const msg_t& msg);
msg_t* ptr;
order_result_t& result;
const place_order_t* p = static_cast<const place_order_t*>(req.buf);

// ❌
void recv(const msg_t & msg);
msg_t * ptr;
msg_t &result;
static_cast<const place_order_t *>(req.buf);
```

适用于参数、局部变量、成员、返回类型与 C++ 风格转换。批量：`scripts/format-ptr-ref-attach.py`（已接入 `format-cpp.py`）。脚本用声明上下文启发式，避免把 `a * b` / `a & b` 等二元运算误改。

## 只有一条语句的 if 写成一行

`if` 块里只有一条单行语句时（`return`、`continue`、`break`、函数调用、赋值等），语句直接跟在 `if` 那一行，不加大括号：

```cpp
// ✅
if (shut_down_) return;

if (state_ == kErred) return ack_state_t::kRejected;

if (supported) add_signal(sub_sig, receptor, deferred);

if (mkt_state == ack_state_t::kPending) continue;

// ❌
if (shut_down_)
{
    return;
}
```

- 只管「条件写在一行、块里只有一条写在一行里的语句、后面没有 `else`」的情况；语句行尾的 `//` 注释跟着挪到同一行。
- 合并后超过 160 列的照旧分行加大括号。
- 照旧用大括号的：`else if` 分支、多行条件、块里有多条语句、语句本身跨行、语句里带 `{` `}`（lambda、花括号初始化）、块里是嵌套的 `if` / `for` / `while` / `switch` 等。
- 相邻的两个 `if` 之间照样空一行（见 `format-if-blank-line.py`）。

批量：`scripts/format-if-single-line.py`（已接入 `format-cpp.py`；`--check` 只报告不改；保留 CRLF 行尾）。

## 工具

```bash
# 批量格式化（跳过 vendor SDK）
python3 scripts/format-cpp.py

# 审计 / CI 检查（有问题则 exit 1）
python3 scripts/check-cpp-format.py
python3 scripts/audit-cpp-format.py   # 同上，输出详情

# 可选：未使用 using / include（默认 dry-run；写盘需 --apply，见 scripts/README）
python3 scripts/apply-unused-usings.py src tests
```

`format-cpp.py` 依次运行：版权头 → 继承冒号 → 构造函数 init-list 冒号缩进 → 访问缩进 → 匿名/嵌套 namespace → 函数后空行 → 单语句 if 写成一行 → 相邻 if 空行 → 头文件 `*/` 后空行清理 → 指针/引用附着（`Type&` / `Type*`）→ 函数 / 类型注释（`format-comments.py`）。

清理未使用 `using` / `#include` 的脚本说明与 `--namespaces` 编译验证用法见 [scripts/README.md §开发与维护](../scripts/README.md#开发与维护可选)。

## 范本文件

| 场景 | 路径 |
|------|------|
| 单测结构 | `tests/backtest/bridge_regression_smoke_test.cpp` |
| 成员函数空行 | `tests/md/md_test.cpp` |
| fake 类 | `tests/md/md_fake.h` |
| 头文件链路注释 | `src/core/signal/algorithm/datum_t.h` |
| 注释写法 | `src/core/time/trading_hours_t.h`、`src/core/time/trading_hours_t.cpp` |
| 策略类 | `src/core/pricer/strategy/regression_t.h` |

## CI

GitHub Actions 在构建单测前运行 `scripts/check-cpp-format.py`（见 [`.github/workflows/ci.yml`](../.github/workflows/ci.yml)）。
