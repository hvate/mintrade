# config — configuration templates

Template files for ploutus demos (moved from `src/examples/python/` and `src/examples/cpp/`). Copy and rename before use; see [docs/CONFIG.md](../docs/CONFIG.md) for field reference and runtime loading.

| Template | Copy to | Purpose |
|----------|---------|---------|
| `signals.example.conf` | `signals.conf` | Signal Server factor definitions |
| `symbol_list.example.conf` | `symbol_list.conf` | Port → contract mapping |
| `strategy_info.example.conf` | `strategy_info.conf` | Full strategy parameters |
| `strategy.example.conf` | `strategy.conf` | Minimal Ts-skeleton stub (`rb.1`) |
| `risk.example.conf` | `risk.conf` | Risk limits and margin |
| `ctp_config.example.json` | e.g. `ctp_config.json` | CTP connection JSON (`PLOUTUS_CTP_CONFIG`); local `ctp_config.json` **gitignored** |
| `instrs.example.txt` | `instrs.txt` | Middleware MD subscription list |
| `ploutus.json`, `template.json` | — | Legacy ploutus runtime JSON（**gitignored**；参考布局用 `ctp_config.example.json`） |

**Runtime files** (local copies, not listed in CONFIG.md 总览): `signals.conf`, `symbol_list.conf`, `strategy_info.conf`, `strategy.conf`, `risk.conf`, `ctp_config.json`, `instrs.txt`, `all_vars_list.conf`.

Documentation index: [docs/README.md](../docs/README.md). **`strategy_info.conf` 字段说明**：[CONFIG.md § strategy_info.conf](../docs/CONFIG.md#strategy_infoconf)；`pricer_type` 行为见 [PRICER_TYPE.md](../docs/PRICER_TYPE.md)。
