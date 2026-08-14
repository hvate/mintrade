# Agent 指南（mintrade / ploutus）

## C++ 代码规范

修改 `src/` 或 `tests/` 下 C++ 时，遵循项目排版与注释规范：

- **总览（始终生效）**：`.cursor/rules/cpp-style.mdc`
- **详细文档**：[`docs/CPP_STYLE.md`](docs/CPP_STYLE.md)

### 第三方 SDK — 不管

**不要**格式化、加版权头或审计以下路径：

- `thirdparty/**`
- `src/adapters/*/v*/include/**`、`x1v*/include/**`、`l2v*/include/**`
- `src/adapters/sipui/sipui_*/**`
- `tests/fakeit.hpp`

业务 adapter 源码（如 `src/adapters/ctp/td_exchange_t.cpp`）**要**遵守规范。

### 工具

```bash
python3 scripts/format-cpp.py          # 批量应用（含 Type& / Type* 附着）
python3 scripts/check-cpp-format.py    # 检查（CI 同款）
```

指针/引用：`const msg_t& msg`、`msg_t* ptr`（不要 `msg_t & msg` / `msg_t * ptr`）。详见 `docs/CPP_STYLE.md`。
