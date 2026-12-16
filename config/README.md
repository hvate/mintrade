# config — configuration templates

Template files for ploutus demos (moved from `src/examples/python/` and `src/examples/cpp/`). Copy and rename before use; see [docs/CONFIG.md](../docs/CONFIG.md) for field reference and runtime loading.

| Template | Copy to | Purpose |
|----------|---------|---------|
| `signals.example.conf` | `signals.conf` | Signal Server factor definitions |
| `symbol_list.example.conf` | `symbol_list.conf` | Port → contract mapping |
| `strategy_info.example.conf` | `strategy_info.conf` | Full strategy parameters |
| `strategy.example.conf` | `strategy.conf` | Minimal Ts-skeleton stub (`rb.1`) |
| `risk.example.conf` | `risk.conf` | Risk limits and margin |
| `ctp_config.example.json` | `ctp_config.json` | 柜台账号文件（含密码）：**必须 `chmod 600`**，被 `.gitignore` 忽略；C++ demo 经 `PLOUTUS_CTP_CONFIG` 读，Python 经 `ploutus.accounts` 读 |
| `ctp_config.multi.example.json` | `ctp_config.json` | 同上，多个交易账户的写法（`run.accounts`：每个账户的 td 条目、策略、风控文件） |
| `instrs.example.txt` | `instrs.txt` | Middleware MD subscription list |

**Runtime files** (local copies, not listed in CONFIG.md 总览): `signals.conf`, `symbol_list.conf`, `strategy_info.conf`, `strategy.conf`, `risk.conf`, `ctp_config.json`, `instrs.txt`, `all_vars_list.conf`.

账号以前写在仓库里（旧 `ctp_config.json`、`ploutus.json`、`template.json` 和示例脚本），已从仓库删除，旧密码仍在 git 历史里，须到柜台改密码。拉取后运行 `python3 scripts/migrate_accounts.py` 把旧账号搬进本地 `ctp_config.json`（权限 600），说明见 [CONFIG.md § ctp_config.json](../docs/CONFIG.md#ctp_configjson)。

Documentation index: [docs/README.md](../docs/README.md). **`strategy_info.conf` 字段说明**：[CONFIG.md § strategy_info.conf](../docs/CONFIG.md#strategy_infoconf)；`pricer_type` 行为见 [PRICER_TYPE.md](../docs/PRICER_TYPE.md)。
