# 适配器 SDK 版本升级指南

本文说明如何将 CTP、XTP、REM 等**已有适配器**的厂商 SDK 升级到新版本目录，并完成 CMake 重配、编译与验证。SDK 的获取与放置规则见 **[VENDOR_SDK.md](VENDOR_SDK.md)**；新增适配器（非升级）见 **[CONTRIBUTING.md](CONTRIBUTING.md)**。

---

## 何时需要升级

- 期货公司 / 券商要求接入**新 API 版本**（CTP 常见）。
- 厂商 `.so` 文件名或头文件路径变更。
- 修复厂商 bug 或接入新柜台功能（需对应 `md_exchange_t` / `td_exchange_t` 代码改动时，升级 SDK 通常是第一步）。

每个适配器目录**只保留 CMake 当前引用的一版** SDK，避免多版本并存导致链接到错误库。

---

## 通用升级流程

以 CTP 为例；其他适配器仅替换 `*VER` 变量名与目录名（见 [VENDOR_SDK.md 各适配器表](VENDOR_SDK.md#各适配器版本目录与必需-so)）。

### 1. 确认目标版本与文件清单

1. 从期货公司 / 厂商取得 Linux x64 SDK 包。
2. 打开 `src/adapters/<name>/CMakeLists.txt`，记录当前版本变量（如 `CTPVER`）及 `VENDOR_LIBS` 中**每一个** `.so` 路径。
3. 解压新 SDK，核对 `include/` 与 `lib/` 下文件名是否与 `VENDOR_LIBS` 一致；若不一致，要么在 `lib/` 下建**同名符号链接**，要么同步修改 `VENDOR_LIBS`（下一步）。

### 2. 放置新 SDK 目录

```text
src/adapters/ctp/<新版本>/     # 例如 v6.7.2
├── include/
└── lib/
    ├── thostmduserapi_se.so
    ├── thosttraderapi_se.so
    └── LinuxDataCollect.so    # 以 CMake 列表为准
```

**DFITC** 等需**多个版本子目录**的适配器：三个 `*VER` 变量（`DFITCVER`、`X1FITCVER`、`L2FITCVER`）须**同时**齐备，见 `src/adapters/dfitc/CMakeLists.txt`。

### 3. 修改 CMake 版本变量

编辑 `src/adapters/<name>/CMakeLists.txt`，更新 `*VER` 及（若需要）`VENDOR_LIBS`：

```cmake
# 示例：src/adapters/ctp/CMakeLists.txt
set(CTPVER v6.7.2)   # 原 v6.3.15 → 新目录名

ploutus_adapter_module(
    NAME ctp
    ...
    INCS ${CMAKE_CURRENT_SOURCE_DIR}/${CTPVER}/include
    VENDOR_LIBS
        ${CMAKE_CURRENT_SOURCE_DIR}/${CTPVER}/lib/thostmduserapi_se.so
        ...
)
```

各适配器版本变量速查：

| 目录 | CMake 变量 |
|------|------------|
| `ctp/` | `CTPVER` |
| `xtp/` | `XTPVER` |
| `ustp/` | `USTPVER` |
| `ustpl2/` | `USTPL2VER` |
| `rem/` | `REMVER` |
| `remd/` | `REMDVER` |
| `oes/` | `MDSVER` |
| `oescap/` | `OESVER` |
| `sipui/` | `SIPUIVER` |
| `dfitc/` | `DFITCVER`、`X1FITCVER`、`L2FITCVER` |
| `gxmd/` | `GXMDVER` |
| `gxl2p/` | `GXL2VER` |
| `dcel2/` | `DCEL2VER` |

### 4. 适配 C++ 源码（若 API 有破坏性变更）

若新 SDK 头文件结构体字段、回调签名或枚举值有变：

1. 编译一次，根据报错修改 `src/adapters/<name>/md_exchange_t.*`、`td_exchange_t.*`。
2. 勿改 Protobuf 线协议字段名（见 [NAMING.md](NAMING.md)）。
3. 若仅 `.so` 更名而 API 兼容，通常只改 CMake 即可。

### 5. 删除旧版本目录

确认新目录构建通过后，删除 `src/adapters/<name>/<旧版本>/`，避免误用旧库。

### 6. 清理构建并重新配置

```bash
rm -rf build
scl enable devtoolset-10 bash
bash scripts/build-centos7.sh
```

或手动：

```bash
rm -rf build && mkdir build && cd build
cmake .. -DCMAKE_TOOLCHAIN_FILE=../cmake/toolchains/centos7-devtoolset-10.cmake
cmake --build . --target ploutus
```

配置阶段应**不再**出现 `Skipping <name> adapter`（除非故意 `-DPLOUTUS_BUILD_<NAME>=OFF`）。

**CTP 链接提示**：`thost*.so` 无 `lib` 前缀时，CMake 会在同目录生成 `libthost*.so` 符号链接；若链接仍失败，见 [VENDOR_SDK.md 自检清单](VENDOR_SDK.md#自检清单)。

### 7. 验证运行时 bundle

```bash
ls build/ploutus/*.so          # 应含新拷贝的厂商 .so
file build/ploutus/libc_mod.so
ldd build/ploutus/libc_mod.so  # 可选：确认 rpath 解析
```

---

## 升级后测试清单

| 步骤 | 说明 |
|------|------|
| **配置无 skip** | `cmake ..` 日志中目标适配器未被 Skipping |
| **静态库** | `libs/lib<name>.a` 已重新生成（时间戳新于升级前） |
| **厂商库拷贝** | `build/ploutus/` 下为新版本 `.so` |
| **单元测试**（可选） | `-DPLOUTUS_BUILD_TESTS=ON` 且已 `fetch-vendor.sh` 后 `cmake --build . --target ut` |
| **仿真连接** | 使用 `src/examples/python/<name>.py` 或自有脚本，`bash scripts/run-ploutus.sh python2 ...`（设置 `PLOUTUS_HOME` / devtoolset `libstdc++`），验证登录、订阅、下单（仿真环境） |
| **日志** | 无 `dlopen` / 符号未定义；`mkt.cpp` 工厂未对对应 `type` 返回 `nullptr` |

无实盘 / 仿真环境时，至少完成**编译 + `libc_mod.so` + 厂商 `.so` 同目录**三项。

---

## 常见问题

| 现象 | 处理 |
|------|------|
| `Skipping ctp adapter: vendor SDK missing` | 对照 [VENDOR_SDK.md](VENDOR_SDK.md) 检查每个 `VENDOR_LIBS` 路径是否存在 |
| 链接找不到 `-lthost*` | 确认 CTP `lib/` 下 `.so` 齐全；删 `build` 重配 |
| 运行加载旧 `.so` | 确认 `LD_LIBRARY_PATH` 优先 `build/ploutus/`；检查是否残留旧版本目录 |
| 多适配器仅升级其一 | 各适配器独立；未升级的无需改动 |
| CI 无 SDK | GitHub Actions 可跳过缺失适配器；本地升级不影响 CI 默认流程（见根 [README.md CI 节](../README.md)） |

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **SDK 放置** | [VENDOR_SDK.md](VENDOR_SDK.md) |
| **能力矩阵** | [ADAPTERS.md](ADAPTERS.md) |
| **新增适配器** | [CONTRIBUTING.md](CONTRIBUTING.md) |
| **命名规范** | [NAMING.md](NAMING.md) |
| **排错** | [TROUBLESHOOTING.md](TROUBLESHOOTING.md) |
| **文档总索引** | [docs/README.md](README.md) |
