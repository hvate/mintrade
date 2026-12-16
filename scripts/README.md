# scripts/ — 构建与运行脚本

> **本文件是构建/运行命令的权威说明**（`build-*.sh`、`run-ploutus.sh`、`run-cpp-demos.sh`、环境变量与 CI 对齐步骤）。根 [README.md](../README.md) 仅保留快速开始摘要；CMake 选项表见根 README「常用 CMake 选项」或 [CONTRIBUTING.md](../docs/CONTRIBUTING.md)。

仓库根目录 `scripts/` 下的 Shell/Python 辅助脚本。**在仓库根执行**（`cd /path/to/mintrade`），除非脚本说明另有要求。

运行时产物在 **`build/ploutus/`**（`libc_mod.so`、Python 包、厂商 `.so` 副本）；静态库在 **`libs/`**。

---

## 首次环境（CentOS 7）

| 脚本 | 权限 | 作用 |
|------|------|------|
| [`bootstrap-centos7.sh`](bootstrap-centos7.sh) | **root** | `yum` 安装 devtoolset-10、编译工具、Python2、libpcap；**默认 vendored 构建**仍需要 openssl/boost 等；`zeromq-devel` / `librabbitmq-devel` / `protobuf-devel` 供 **系统库覆盖**（`-DPLOUTUS_USE_SYSTEM_LIBS=ON`，含 CI `build-ut/`）；pip 安装 cmake；调用 `fix-libpcap-soname.sh` |

```bash
sudo bash scripts/bootstrap-centos7.sh
scl enable devtoolset-10 bash   # 或依赖 build-centos7.sh 自动选 toolset
```

**默认 CMake（`build-centos7.sh` 已写入）**：`PLOUTUS_USE_THIRDPARTY=ON`、`PLOUTUS_USE_SYSTEM_LIBS=OFF`、`PLOUTUS_USE_SYSTEM_PROTOBUF=OFF`。缺失的 vendored 源码由 **`thirdparty/fetch-vendor.sh`** 拉取（脚本内自动调用）。**spdlog** 始终 bundled；新克隆可手动 `bash thirdparty/fetch-vendor.sh --spdlog-only`。

---

## 构建

| 脚本 | 输出 | 说明 |
|------|------|------|
| [`build-centos7.sh`](build-centos7.sh) | `build/ploutus/` | **默认**：vendored thirdparty + CTP + ZMQ/AMQP；其余适配器默认 OFF，追加 `-DPLOUTUS_BUILD_<名字>=ON` 打开；SDK 缺失时 CMake **跳过** 该适配器 |
| [`build-minimal.sh`](build-minimal.sh) | 同上 | **CTP + 核心 + ZMQ/AMQP**；显式关闭其余柜台（与现在的默认选项一致） |
| [`build-replay.sh`](build-replay.sh) | 同上 + `demo_*` | **回放/回测**：核心 + CTP + C++ demo；**无** ZMQ/AMQP；其余柜台 OFF |

### 常用环境变量

| 变量 | 默认 | 说明 |
|------|------|------|
| `BUILD_DIR` | `build` | CMake 构建目录（须相对仓库根，避免 `build/build/` 嵌套） |
| `BUILD_TYPE` | `Release` | CMake 构建类型 |
| `JOBS` | `nproc` | 并行编译线程数 |
| `PLOUTUS_TOOLSET_ROOT` | 自动检测 | 如 `/opt/rh/devtoolset-10` |

### 示例

```bash
# 全量（推荐首次验证）
bash scripts/build-centos7.sh

# CTP 快速迭代
bash scripts/build-minimal.sh

# 回测 + C++ demo（无中间件）
bash scripts/build-replay.sh

# 追加 CMake 选项
bash scripts/build-centos7.sh -DPLOUTUS_BUILD_CTP=OFF -DPLOUTUS_BUILD_TESTS=ON

# 清理后重编
rm -rf build && bash scripts/build-centos7.sh
```

构建成功后检查：

```bash
ls build/ploutus/libc_mod.so
ls build/ploutus/*.so    # 含拷贝的厂商库（若 SDK 在树内）
```

---

## 运行 Python / 示例

| 脚本 | 作用 |
|------|------|
| [`run-ploutus.sh`](run-ploutus.sh) | 设置 `PLOUTUS_HOME`、`LD_LIBRARY_PATH`、devtoolset **`libstdc++.so.6`**；**所有 Python 示例应优先经此脚本** |

```bash
# 运行示例
bash scripts/run-ploutus.sh python2 src/examples/python/backtest/replay.py

# 仅导出环境（当前 shell）
source scripts/run-ploutus.sh
python2 src/examples/python/backtest/replay.py

# 冒烟
bash scripts/run-ploutus.sh python2 -c "from ploutus import c_mod; print('ok')"
```

| 变量 | 默认 | 说明 |
|------|------|------|
| `PLOUTUS_HOME` | `build/ploutus` | 运行时包目录 |
| `PLOUTUS_CTP_LIB` | `src/adapters/ctp/v6.3.15/lib` | CTP 厂商库（若存在则加入 `LD_LIBRARY_PATH`） |
| `PLOUTUS_TOOLSET_ROOT` | devtoolset-10/7 | 解决 `CXXABI_1.3.11` 等运行时错误 |

示例内路径解析见 [`src/examples/python/ploutus_env.py`](../src/examples/python/ploutus_env.py)（`PLOUTUS_REPLAY_*`、`PLOUTUS_CONFIG_DIR`）。

### 柜台账号

| 脚本 | 作用 |
|------|------|
| [`generate_live_configs.py`](generate_live_configs.py) | 交互生成 `demo_ctp_live` 的 5 个配置；密码不回显、打印遮掉，`ctp_config.json` 写成 600 |
| [`migrate_accounts.py`](migrate_accounts.py) | 一次性：把以前写在仓库里的账号从历史提交搬进本地 `config/ctp_config.json`（600），只打印账号名 |

账号文件格式、命名和环境变量见 [CONFIG.md § ctp_config.json](../docs/CONFIG.md#ctp_configjson)。

---

## C++ demo

| 脚本 | 作用 |
|------|------|
| [`run-cpp-demos.sh`](run-cpp-demos.sh) | 若无 `demo_*` 则 `build-replay.sh`；按 **分组** 串行跑 C++ demo（默认 `core` = 24 个离线；`backtest` = 3 个快烟；`list` 查看全部分组） |

```bash
bash scripts/run-cpp-demos.sh              # 默认 core：24 个离线 demo
bash scripts/run-cpp-demos.sh backtest     # 快烟：3 个因子 / regression demo
bash scripts/run-cpp-demos.sh list         # 打印分组与 demo 名
```

细节见 [src/examples/cpp/README.md](../src/examples/cpp/README.md)。

---

## 头文件与 libpcap

| 脚本 | 权限 | 作用 |
|------|------|------|
| [`create-include-symlinks.sh`](create-include-symlinks.sh) | 普通用户 | 维护 `include/ploutus/` → `src/core/` 符号链接（CMake 也会自动维护） |
| [`check-libpcap.sh`](check-libpcap.sh) | 普通用户 | 检查 `libpcap.so.0.8`（gxl2p）；`--fix` 调用 fix 脚本；`--warn-only` 供 CI |
| [`fix-libpcap-soname.sh`](fix-libpcap-soname.sh) | 常需 **root** | 在 `/lib64` 与 `build/ploutus/` 创建 `libpcap.so.0.8` 兼容 symlink |

```bash
bash scripts/check-libpcap.sh
sudo bash scripts/fix-libpcap-soname.sh
```

**勿在 git 仓库内**为 libpcap 建 symlink 并提交。

---

## 开发与维护（可选）

| 脚本 | 作用 |
|------|------|
| [`format-cpp.py`](format-cpp.py) | **批量应用** C++ 排版（版权头、继承冒号、namespace、函数/if 空行等）；**跳过** vendor SDK（见 [`cpp_format_common.py`](cpp_format_common.py)） |
| [`check-cpp-format.py`](check-cpp-format.py) | CI / 本地检查，有问题 exit 1 |
| [`format-log-messages.py`](format-log-messages.py) | 日志格式（[`docs/LOGGING.md`](../docs/LOGGING.md)）：`--check` 检查 / `--diff` 预览 / `--apply` 修正 |
| [`audit-cpp-format.py`](audit-cpp-format.py) | 同上，输出详细违规列表 |
| [`check-unused-includes.py`](check-unused-includes.py) | 扫描 C++ 未使用 `#include`（需 `compile_commands.json`） |
| [`apply-unused-includes.py`](apply-unused-includes.py) | 批量移除未使用 include（慎用，需 review） |
| [`apply-unused-usings.py`](apply-unused-usings.py) | 扫描/移除未使用 `using` / `using namespace`（见下） |

### 未使用 `using`（`apply-unused-usings.py`）

默认只扫 `.cpp`，跳过 vendor SDK（与 [`cpp_format_common.py`](cpp_format_common.py) 相同）。**默认 dry-run**；加 `--apply` 才写盘。改完后请人工 review。

| 模式 | 行为 |
|------|------|
| 默认（静态） | `using ns::name;`：短名在文件其余处无标识符引用则视为未用；**跳过** `using namespace` 与 `using T = U;` |
| `--aliases` | 一并考虑类型别名 |
| `--verify` | 对静态候选再做 `-fsyntax-only` 确认（需 `--compile-db` + `--build-dir`） |
| `--namespaces` | 对 `using namespace` 试删并编译验证（强制要 compile db；无 compile entry 的文件只保留静态结果，不删 namespace） |
| `--headers` | 同时扫 `.h` / `.hpp` |
| `-j N` | 编译验证并行 worker 数（默认 1） |

```bash
# 快速静态扫描（推荐日常）
python3 scripts/apply-unused-usings.py src tests

# 写盘
python3 scripts/apply-unused-usings.py --apply src tests

# using namespace：需先有 compile_commands.json（如 build-centos7.sh 产物）
mkdir -p build/unused-usings-tmp
python3 scripts/apply-unused-usings.py --namespaces \
  --compile-db build/compile_commands.json \
  --build-dir build/unused-usings-tmp -j 8 \
  src tests
# 确认输出后再加 --apply
```

未使用 `#include` 同类工具：`check-unused-includes.py` / `apply-unused-includes.py`（参数为 `compile_db build_dir paths…`）。

单测与 Catch2 获取见 [tests/README.md](../tests/README.md)、[`thirdparty/fetch-vendor.sh`](../thirdparty/fetch-vendor.sh)。

---

## 与 CI 的对应关系

[`.github/workflows/ci.yml`](../.github/workflows/ci.yml) 大致等价于：

1. `bootstrap-centos7.sh`
2. **`check-cpp-format.py`**（vendor SDK 已排除）
3. `build-centos7.sh`
3. `build-rpm-smoke.sh` → 上传 `build/dist/*.rpm` → `verify-rpm-install.sh`（`continue-on-error`）
4. 增量 `-DPLOUTUS_BUILD_CPP_EXAMPLES=ON` + `run-cpp-demos.sh backtest`（3 个离线因子 demo）
5. `run-ploutus.sh` 加载 `libc_mod.so` 冒烟
6. Replay smoke（generate → verify → MdReplayer，见 [CI_REPLAY.md](../docs/CI_REPLAY.md)）
7. 独立 `build-ut/` + `ctest -R ploutus_ut`

本地对齐 CI 单测：见 **[tests/README.md](../tests/README.md)** §快速开始（`bash thirdparty/fetch-vendor.sh --catch-only` → 独立 `build-ut/` → `ctest -R ploutus_ut`）。

---

## 相关文档

- [docs/README.md](../docs/README.md) — `docs/` 分类索引
- [TROUBLESHOOTING.md](../docs/TROUBLESHOOTING.md) — 常见构建/运行错误
- [CI_REPLAY.md](../docs/CI_REPLAY.md) — 录播回放冒烟
- [LEARNING.md](../docs/LEARNING.md) — Phase 0 上手
- [VENDOR_SDK.md](../docs/VENDOR_SDK.md) — SDK 放置与 `Skipping adapter`
- [ADAPTERS.md](../docs/ADAPTERS.md) — 13 适配器矩阵、Python `type` 速查
- [CONTRIBUTING.md](../docs/CONTRIBUTING.md) — 构建选项与测试约定
