# 项目长期约定（mintrade / ploutus）

- 代码修复方案以**最合理设计**为准，不以“改动范围最小”为首要目标；先做 critical review，再给 elegant/refined design，并说明为什么拒绝最小补丁式方案。
- 用户明确要求：`src/` 目录下函数定义之间保留 **2 个空行**。
- Ts 现行链路：`trade_server_t` 编排 `rule_chain_t + order_ledger_t + order_router_t`；旧 `sm → pm → sc → om` 源文件已删除，不再参与编译。
- 文档冻结要求已于 2026-12-04 解除，已完成全量同步；后续生产代码改动仍需同步对应文档。
- 输出代码修复时，用户偏好完整、可直接替换的代码段与精确行号，而不只是文字描述；但“先给方案”阶段不要落盘。
- `trade_server_t` 并发契约（路线 B）：所有 public 入口持同一把 `recursive_mutex`，覆盖 `view() → check() → place() → add()` 与 `apply() → route()`；外部并发安全，同步重入由递归锁承接。若未来要把外部 IO 移出临界区，走 Actor / 单写者队列（路线 A），不要在锁内做丢弃式线程守卫。
- 策略账本地权威：`position_monitor_t` 只按 `PLC_ORD / ORD_STS` 增量维护，不回头向 Ts 查仓位；`register_strategy`、`close_position`、`explicit_direction` 已整条撤销。
