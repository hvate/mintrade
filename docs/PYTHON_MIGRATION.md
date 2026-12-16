# Python 2.7 → 现代 Python 迁移规划

本文档为**规划说明**，描述 ploutus 当前 Python 2.7 + ctypes 绑定的现状、EOL 风险与可选迁移路径。**不包含**完整迁移实现步骤；具体排期由团队按业务优先级决定。

---

## 当前状态

| 项 | 说明 |
|----|------|
| **策略运行时** | Python **2.7**（README 与 `scripts/bootstrap-centos7.sh` 安装 `python2-devel`） |
| **绑定方式** | **ctypes** 加载 `build/ploutus/libc_mod.so`（见 `src/python/scripts/c_mod.py`） |
| **C++ 扩展** | `src/python/*.cpp` 编译为单一共享库 `libc_mod.so`，导出 C 风格工厂与回调 |
| **Python 包** | `src/python/scripts/`（`mkt`、`prc`、`db`、`strategy` 等），构建时复制到 `build/ploutus/` |
| **安装** | `cd build && python2 setup.py install --force` |

典型调用链：

```text
Python 2.7 脚本 → ctypes.CDLL("libc_mod.so") → C++ exchange / trade / signal 对象
```

CentOS 7 上 Python 2.7 仍可通过 devtoolset 环境编译运行，但 **Python 2.7 已于 2020-01-01 EOL**，无安全更新；新部署应规划退出 2.7。

---

## 为何要迁移

1. **安全与合规**：EOL 解释器无法满足多数机构基线要求。
2. **依赖生态**：Protobuf、科学计算、运维工具链已以 Python 3 为主。
3. **人才与维护**：新代码与示例难以在 2.7 上复用。
4. **操作系统**：未来若升级至 RHEL 8+ / 新发行版，系统可能不再提供 `python2`。

**暂不迁移仍可接受的情况**：现有 CentOS 7 实盘稳定、策略全在 2.7、且团队暂无人力；但应至少锁定镜像与依赖版本，并记录本规划。

---

## 迁移选项对比

### 方案 A：Python 3 + 保留 ctypes（改动相对小）

**思路**：将 `src/python/scripts/` 改为 Python 3 语法（`print` 函数、`bytes`/`str` 区分等），继续通过 ctypes 调用**现有** `libc_mod.so`（C ABI 不变则 `.so` 可复用）。

| 优点 | 缺点 |
|------|------|
| 不动 C++ 导出层，风险集中在 Python 脚本 | ctypes 仍脆弱（结构体布局、回调、GIL） |
| 可分批迁移示例与策略包 | 需全面回归所有 `c_mod` 调用与回调 |
| 与当前架构一致 | Protobuf Python 3 生成代码需重新生成 / 校验 |

**适用**：策略以薄 Python 层为主、希望**最快**脱离 2.7。

### 方案 B：pybind11（或类似）原生扩展（改动大、长期更稳）

**思路**：用 pybind11 将核心类型（`Md`、`Td`、`Ts`、`Strategy` 等）直接暴露为 Python 3 模块，逐步替代 ctypes + 手写 C 导出。

| 优点 | 缺点 |
|------|------|
| 类型安全、异常与文档更好 | 需重写 / 包装 `src/python/*.cpp` 导出面 |
| 更易暴露 STL / 现代 C++ API | 构建系统需链接 Python 3 dev 包 |
| 便于单元测试与 IDE 提示 | 迁移周期长，需双轨或硬切换 |

**适用**：计划长期维护 Python 策略层、愿意投入 C++/Python 边界重构。

### 方案 C：策略层下沉 C++，Python 仅运维（最小 Python 面）

**思路**：新策略以 C++ `regression_t` 等为主；Python 只保留配置、监控、下单脚本（可用 3.x 小工具通过 subprocess / gRPC 调用）。

| 优点 | 缺点 |
|------|------|
| 降低 Python 绑定维护成本 | 策略研发习惯需改变 |
| 延迟路径更可控 | 现有 Python 策略需重写或冻结 |

**适用**：团队以 C++ 为核心、Python 仅辅助。

---

## 建议阶段（参考时间线，非承诺）

以下为**规划级**里程碑，可按人力压缩或拉长：

| 阶段 | 目标 | 建议产出 |
|------|------|----------|
| **P0 — 摸底**（1–2 周） |  inventory | 列出全部 `python2` 调用点、策略仓库依赖、`libc_mod` 导出符号表；CI 增加「import 烟测」可选 job |
| **P1 — 双栈准备**（2–4 周） | 方案选定 | 若选 A：在分支上用 Python 3 跑通 `replay.py` / 单柜台示例；若选 B：pybind11  POC（单类型 `Md`） |
| **P2 — 核心包迁移**（1–3 月） | `mkt`/`prc`/`db` 在 Py3 可用 | 更新 `setup.py`、文档与 `bootstrap` 脚本；Protobuf py3 生成物纳入构建 |
| **P3 — 策略与实盘**（按业务） | 生产切换 | 仿真 → 小流量 → 全量；保留 2.7 回滚包直至稳定 |
| **P4 — 收尾** | 移除 2.7 | 删 `python2` 依赖说明、旧脚本分支；可选 ctypes → pybind11 第二阶段 |

团队若**短期无迁移计划**：在 README 与本文件注明「当前生产基线：Python 2.7 + CentOS 7」，并避免在新策略中引入仅支持 Py3 的第三方库。

---

## 技术注意点（任一方案）

1. **字符串与 bytes**：柜台 API 与 Protobuf 中大量 `char[]` / `std::string`；ctypes 与 pybind11 对编码约定须统一（通常 UTF-8 或 GBK，与现网一致）。
2. **回调与 GIL**：行情 / 委托回调从 C++ 线程进入 Python 时，须正确处理 GIL（ctypes 现有模式需在 Py3 下复测）。
3. **`setup.py` / RPM**：`PLOUTUS_BUILD_RPM` 路径见 [packaging/README.md](../packaging/README.md)，迁移时需改 spec 中 Python 版本。
4. **示例与测试**：`src/examples/python/*.py`、`tests/` 中若有 Python 脚本，纳入回归集。
5. **与 C++ 升级解耦**：Python 迁移可与 [ADAPTERS_UPGRADE.md](ADAPTERS_UPGRADE.md) 并行，但发布时应固定「ploutus 版本 + Python 版本 + SDK 版本」三元组。

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **Python 用法（现状）** | 根 [README.md § Python 用法](../README.md#python-用法) |
| **构建与贡献** | [CONTRIBUTING.md](CONTRIBUTING.md) |
| **示例环境变量** | [src/examples/README.md](../src/examples/README.md) |
| **运行时库路径** | [TROUBLESHOOTING.md](TROUBLESHOOTING.md)、[VENDOR_SDK.md](VENDOR_SDK.md) |
| **文档总索引** | [docs/README.md](README.md) |
