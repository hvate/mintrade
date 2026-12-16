# 日志规范

所有业务代码通过 `PLOUTUS_LOGD/I/W/E/C`（`src/core/log/logger_t.h`）输出日志，不直接用 `std::cout` / `printf`。
vendor SDK 不在范围内（排除规则同 [`CPP_STYLE.md`](CPP_STYLE.md)）。

## 一行日志的样子

```
[2026-12-09 15:48:30.386] [info] [thread 8828] [trade_server_t.cpp on_open_orders_report:848] [trade_server] open orders snapshot applied rows=3 live_external=1
└──────────────── logger 自动输出：时间、级别、线程、文件 函数:行 ────────────────┘ └──── 代码里写的部分 ────┘
```

时间、级别、线程、文件、函数、行号都由 logger 的 pattern 自动加上，**消息里不要重复写函数名或文件名**。

代码里写的部分固定为：

```
[模块] 事件描述 key=value key=value
```

## 规则

### 1. 模块标签

- 每条日志以模块标签开头：小写 snake_case，不带 `_t` 后缀，`]` 后不加冒号，后面接一个空格。
- 模块名：
  - 柜台适配器用目录名：`[ctp]`、`[rem]`、`[xtp]`、`[ustp]`……（几个柜台的源文件都叫 `td_exchange_t.cpp`，只看文件名分不出来）；
  - FTDC 公共模板：`[ftdc_td]`、`[ftdc_md]`；
  - 其他文件用文件名去掉 `_t`：`[trade_server]`、`[order_handler]`、`[signal_server]`、`[cond_trader]`。
- 需要区分实例时用 `[模块:实例]`：`[order_handler:rb_strat]`、`[regression:rb_strat]`。一个进程跑多个账户时，Ts 和它的账本、账户关卡带账户名：`[trade_server:account_a]`、`[order_ledger:account_a]`、`[account_guard:account_a]`（构造 Ts 时给 `account_name`，没给时是不带实例的 `[trade_server]`）。按账户筛日志用 `grep "\[trade_server:account_a\]"`，筛全部账户用 `grep "\[trade_server[]:]"`。
- 模块内的子流程用第二个标签：`[ftdc_td][cancel_order]`、`[ctp][query]`。最多两层。
- 文件内多次使用的标签写成常量，名字统一为 `k_log_tag`（不要用 `_LOG` 这类保留标识符）：

```cpp
namespace
{
    const char* const k_log_tag = "[trade_server]";
}

PLOUTUS_LOGW("{} position query failed, retry in {}s", k_log_tag, delay);
PLOUTUS_LOGD("{}[place_order] contract={} volume={}", k_log_tag, contract, volume);   // 带子标签时贴紧
```

- 标签带实例名时放在成员 `tag_` 里，构造时用 `ploutus::log::instance_tag("模块", 实例名)` 生成（实例名为空时就是 `[模块]`），之后不改，哪个线程读都不用加锁。

### 2. 字段

- 变量值写成 `key=value`，字段之间一个空格；不用 `key: value`、`key:value`、`key {}`、` / ` 分隔。
- key 用小写 snake_case，与代码中的字段名一致：`local_id`、`exch_id`、`order_ref`、`error_id`、`error_msg`。
- 柜台错误统一写 `error_id={} error_msg={}`。CTP 等 FTDC 系柜台的 `ErrorMsg` 是 GBK 编码，写日志前用 `ploutus::utils::gbk_to_utf8(pRspInfo->ErrorMsg)` 转成 UTF-8（纯 ASCII 原样返回，转不了时原样输出），否则日志里是乱码。

```cpp
// 好
PLOUTUS_LOGW("[ctp] front disconnected broker={} user={} reason={}", broker, user, reason);
// 不好
PLOUTUS_LOGW("CTP Server disconnected - login (broker & user): {} & {} - reason: {}", broker, user, reason);
```

### 3. 文字

- 用英文；事件描述简短，先说发生了什么（`login failed`、`order done`、`cancel rejected`）。
- 结尾不加句号，不留空格。
- 不写 `CANNOT`、`ERROR:` 这类大写强调，级别已经说明了严重程度。

### 4. 级别

| 级别 | 用途 | 例子 |
|------|------|------|
| `D` | 排查用细节：每笔回报、每个 tick、查询明细 | 回报字段、`[batch] price=` |
| `I` | 状态变化和生命周期，一天出现有限次 | 连接、登录、快照就绪、订单完结 |
| `W` | 出了异常但系统能自己处理 / 降级 | 查询失败将重试、未知回报被忽略 |
| `E` | 需要人介入：数据可能不一致、功能不可用 | 登录失败、快照多次失败、账本对不上 |
| `C` | 同时输出到控制台的关键提示 | 启动参数、致命配置错误 |

成功的常规应答（如撤单请求被柜台接受）用 `D`，不要用 `I` 刷屏。

会随每个 tick 重复的 `W` / `E`（如策略被拒后下一个 tick 重发同样的单）用 `ploutus::log::log_throttle_t`（`ploutus/log/log_throttle_t.h`）限频：每个键第一条照打，之后间隔内的只计数，过了间隔的下一条照打并带 `suppressed=压掉的条数`。Ts 的准入拒单按（合约，拒单原因）每 10 秒最多一条，策略 `order_handler_t` 的 `[order_rejected]` 按拒单原因同样限频；拒单回报本身照常每笔发给策略、照常处理。不加锁，只在一个线程上用。

### 5. 参数只在级别开着时求值

`PLOUTUS_LOGD/I/W/E` 先判断级别（一次原子读加比较）再求参数：级别关着时 `nano_to_string` 这类参数不会算，每个 tick 走的 `D` 日志关掉后几乎不花时间（实测从约 80 ns 降到 1 ns 以内）。所以：

- 参数里不要写有副作用的表达式（`i++`、改状态的函数调用、`std::map` 的 `operator[]` 插入新键），级别关着时它们不会执行；
- 宏展开成 `void` 表达式，单独成句、放进不带花括号的 `if`、放进三目都和普通函数调用一样；
- `PLOUTUS_LOGC` 另走一路控制台输出，不按文件日志的级别跳过。

## 工具

```bash
# 查看哪些日志不合规范（CI 中执行，有问题 exit 1）
python3 scripts/format-log-messages.py --check

# 预览自动修正（逐条显示前后对比）
python3 scripts/format-log-messages.py --diff

# 自动修正：补模块标签、统一标签写法、key: value → key=value、去掉结尾空格和句号
python3 scripts/format-log-messages.py --apply
```

脚本只改格式串字面量和 `k_log_tag` 常量，不动占位符和参数。事件描述是否清楚、级别是否合适，脚本判断不了，需要写代码和 review 时把关。
