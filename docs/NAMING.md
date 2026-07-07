# Ploutus 命名规范

与仓库内既有 C++ 风格一致；新增或修改 `src/core/`、`src/adapters/*/` 适配器、`src/python/` 绑定代码时请遵守。厂商 SDK 头文件与 **thirdparty/** 不在此规则范围内。

## 源文件 / 头文件

| 类别 | 风格 | 示例 |
|------|------|------|
| `.cpp` / `.h` 文件名 | **snake_case** | `trade_server_t.cpp`, `md_exchange_t.h`, `logger_t.h` |
| 与核心类型同名 | 常带 **`_t` 后缀** | `regression_t.cpp` ↔ `class regression_t` |
| 接口头文件 | **`_i` 后缀** | `sender_i.h`, `receptor_i.h` |
| 工具类（无 `_t` 类型名时） | snake_case，可无 `_t` | `obj_pool.h`, `lf_thread_pool.h` |

- **类名**与主文件名对应（`trade_server_t` / `trade_server_t.cpp`），勿用 PascalCase 源文件名（如 ~~`TradeServer.cpp`~~）。
- 适配器目录：`src/adapters/ctp/`、`src/adapters/rem/` 等，实现文件多为 `md_exchange_t.*`、`td_exchange_t.*`。

## 类型与枚举

| 类别 | 风格 | 示例 |
|------|------|------|
| 类 / 结构体（业务） | snake_case + **`_t`** | `trade_server_t`, `md_exchange_t`, `calendar_time_t` |
| 抽象接口 | snake_case + **`_i`** | `sender_i`, `receptor_i` |
| 嵌套实现类 | snake_case | `exchange_imp_t`（常见于 `*_exchange_t.cpp` 内） |
| Protobuf 生成类型 | 沿用生成名 | `order_t`, `market_data_t`, `msg_t` |

## 函数与方法

| 类别 | 风格 | 示例 |
|------|------|------|
| 成员函数 / 虚方法 | **snake_case** | `send`, `recv`, `reload_config`, `new_trade_server` |
| 工厂静态方法 | snake_case | `trade_server_t::new_trade_server` |
| 文件内 free / static 辅助函数 | snake_case | `reload_config`, `parse_broker_id` |

ploutus 核心与适配器统一 **snake_case** 方法名；勿在同一模块混用 camelCase（如 ~~`reloadConfig`~~）。

## C++ 排版（layout）

命名之外，**继承冒号、include 分组、namespace 缩进**等与 [tests/README.md § 单测 C++ 格式规范](../tests/README.md#单测-c-格式规范) 一致。细则见 Cursor 规则 [`.cursor/rules/src-cpp-style.mdc`](../.cursor/rules/src-cpp-style.mdc)（范本 `src/core/pricer/strategy/regression_t.h`）；中文业务注释见 [`.cursor/rules/cpp-comments.mdc`](../.cursor/rules/cpp-comments.mdc)。

| 项 | 约定 |
|----|------|
| 类继承 | `class foo_t : public bar_t`（冒号前有空格；`final : public` 同理） |
| 类 / struct | 继承冒号前空格：`class foo_t : public bar_t` |
| 访问说明符 | `public:` / `private:` 比类体 `{` 多 4 空格；成员再多 4 空格 |
| `#include` | 同模块 `"..."` → 空行 → `<ploutus/...>` / `<protobuf/...>` → 空行 → 标准库 |
| `namespace` | `{` 独占一行；嵌套每层 4 空格；`.cpp` 内 TU 局部 helper 用匿名 namespace |
| 函数 / 方法定义 | 每个定义结束的 `}` 后空一行（`else`/`catch` 等续接除外） |
| 相邻 `if` | 同级连续 `if` 之间空一行（`else if` 链除外） |
| 多参数换行 | 续行与第一个参数对齐 |

vendor SDK 头（`adapters/*/v*/include/` 等）与 **thirdparty/** 不在排版整改范围内。

## 变量与成员

| 类别 | 风格 | 示例 |
|------|------|------|
| 类私有 / 保护成员 | snake_case + 尾 **`_`** | `td_`, `impl_`, `appid_`, `mutex_` |
| 函数参数、局部变量 | snake_case | `peer_closed`, `broker`, `now` |
| 宏 / 全局常量 | UPPER_SNAKE 或文件内 `static const` | `_TDLOG`, `PL_` 前缀日志宏 |
| Pimpl | `impl_` + `std::unique_ptr<exchange_imp_t>` | 见 `ctp/td_exchange_t.h` |

## 协议与第三方

- **Protobuf / 线协议字段**：不得随意改名，与 `.proto` 及历史客户端一致。
- **柜台 API**（CTP `CThostFtdc*`、REM、XTP 等）：沿用厂商结构体与字段名。

## 禁止

- 勿在同一模块混用风格（如 `reloadConfig`、`td` 无尾 `_` 的私有成员）。
- 勿随意重命名已有公开类型或 Python `libc_mod` 暴露符号；须先与用户确认。

## 对外头文件包含

- 适配器 / Python 绑定 / 测试：使用 **`#include <ploutus/...>`**（例如 `#include <ploutus/log/logger_t.h>`），由 `${PLOUTUS_PUBLIC_INCLUDE_DIR}` 与 `${PLOUTUS_CORE_DIR}` 解析。
- **中间件**（`PLOUTUS_BUILD_ZMQ` / `PLOUTUS_BUILD_AMQP`）：使用 **`#include <zmq/...>`**、**`#include <amqp/...>`**（头文件在 `src/middleware/zmq/`、`src/middleware/amqp/`，由 CMake `INCS` 暴露，**不** symlink 到 `include/ploutus/`）。示例：`#include <zmq/md_exchange_t.h>`、`#include <amqp/channel_t.h>`。
- 核心库内部：继续使用相对路径（如 `#include "../log/logger_t.h"`、`#include "fix/types/fix_types.h"`）。
- **`src/core/fix/`**：FIX 消息类型头，命名空间 `ploutus::fix`；**非**公共 symlink API，且相关 `.cpp`（如 `broker_t.cpp`）默认未编入 `ploutus_core`。

## 参考实现

- 接口：`src/core/interface/`（`sender_i`, `receptor_i`）
- 交易 / 信号：`src/core/trade/trade_server_t.*`，`order_manager_t` / `position_manager_t`（装饰器链，与 `strategy_manager_t` 同用 `*_manager_t`），`src/core/signal/signal_server_t.*`
- FTDC 模板：`src/core/exchange/ftdc/td_exchange_imp_t.h`
- CTP 适配器：`src/adapters/ctp/td_exchange_t.*`，`src/adapters/ctp/md_exchange_t.*`
- CMake 适配器注册：`cmake/PloutusAdapter.cmake`

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **贡献与构建** | [CONTRIBUTING.md](CONTRIBUTING.md) |
| **公共头文件** | [include/ploutus/README.md](../include/ploutus/README.md) |
| **模块术语** | [MODULES.md](MODULES.md) |
| **文档总索引** | [docs/README.md](README.md) |
| **C++ 排版** | [.cursor/rules/src-cpp-style.mdc](../.cursor/rules/src-cpp-style.mdc) |
