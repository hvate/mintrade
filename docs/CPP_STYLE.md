# C++ 排版与注释规范

本仓库 `src/` 与 `tests/` 下的 C++ 代码遵循统一排版。**第三方 vendor SDK 不在范围内**，不要对其运行格式化脚本或要求版权头。

## 排除范围（第三方 SDK — 不管）

- `thirdparty/**`
- `src/adapters/*/v*/include/**`（如 CTP `v6.3.15/include/`、OES `v0.15.5.4-.../include/`）
- `src/adapters/*/x1v*/include/**`、`l2v*/include/**`
- `src/adapters/sipui/sipui_*/**`
- `tests/fakeit.hpp`
- vendor 自带的 `sample.cpp` 等示例源

**要**遵守规范的是业务代码，例如 `src/adapters/ctp/md_exchange_t.h`、`td_exchange_t.cpp`——它们只是 *使用* SDK，本身不是 SDK。

排除逻辑实现在 [`scripts/cpp_format_common.py`](../scripts/cpp_format_common.py) 的 `should_skip()` / `is_vendor_sdk()`。

## 规范索引

| 文档 | 内容 |
|------|------|
| [`.cursor/rules/cpp-style.mdc`](../.cursor/rules/cpp-style.mdc) | 总览（Cursor 始终应用） |
| [`.cursor/rules/src-cpp-style.mdc`](../.cursor/rules/src-cpp-style.mdc) | `src/` 排版 |
| [`.cursor/rules/tests-cpp-style.mdc`](../.cursor/rules/tests-cpp-style.mdc) | `tests/` 排版 |
| [`.cursor/rules/cpp-comments.mdc`](../.cursor/rules/cpp-comments.mdc) | 中文业务注释 |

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

`format-cpp.py` 依次运行：版权头 → 继承冒号 → 构造函数 init-list 冒号缩进 → 访问缩进 → 匿名/嵌套 namespace → 函数后空行 → 相邻 if 空行 → 头文件 `*/` 后空行清理 → 指针/引用附着（`Type&` / `Type*`）。

清理未使用 `using` / `#include` 的脚本说明与 `--namespaces` 编译验证用法见 [scripts/README.md §开发与维护](../scripts/README.md#开发与维护可选)。

## 范本文件

| 场景 | 路径 |
|------|------|
| 单测结构 | `tests/bridge/bridge_regression_smoke_test.cpp` |
| 成员函数空行 | `tests/md/md_test.cpp` |
| fake 类 | `tests/md/md_fake.h` |
| 头文件链路注释 | `src/core/signal/algorithm/datum_t.h` |
| 策略类 | `src/core/pricer/strategy/regression_t.h` |

## CI

GitHub Actions 在构建单测前运行 `scripts/check-cpp-format.py`（见 [`.github/workflows/ci.yml`](../.github/workflows/ci.yml)）。
