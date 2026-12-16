# Contributing to ploutus

## Build (CentOS 7)

```bash
sudo bash scripts/bootstrap-centos7.sh   # once, as root (devtoolset-10, system -devel for optional override)
scl enable devtoolset-10 bash            # C++17 (GCC 10 on CentOS 7)
bash scripts/build-centos7.sh            # default: vendored thirdparty; CMake >= 3.22
```

Artifacts:

- **Runtime**: `build/ploutus/` (`libc_mod.so`, vendor `.so` copies, Python scripts).
- **Static archives**: repo-root [`libs/`](../libs/) (`.a` from `ploutus_core` / `ploutus_live` / `ploutus_backtest`, the combined `libploutus.a`, and adapters; see [`libs/README.md`](../libs/README.md)).
- **Public headers**: [`include/`](../include/) (`include/ploutus/...` symlinks into `src/core/`; see [`include/README.md`](../include/README.md)).

**Default build** uses vendored libraries under `thirdparty/` (`PLOUTUS_USE_THIRDPARTY=ON`, `PLOUTUS_USE_SYSTEM_LIBS=OFF`, `PLOUTUS_USE_SYSTEM_PROTOBUF=OFF`); `build-centos7.sh` runs `fetch-vendor.sh` for missing trees. Logging always uses bundled `thirdparty/spdlog-1.15.0` (async); `spdlog-devel` is not required.

## C++ standard

**C++17 maximum.** Root `CMakeLists.txt` sets `CMAKE_CXX_STANDARD 17` with `CMAKE_CXX_STANDARD_REQUIRED ON`. All first-party targets use `ploutus_apply_common_compile_options()` (`cxx_std_17`). Do not introduce C++20 language features (`std::format`, `std::source_location`, concepts, coroutines, etc.) or `-std=c++20` / `cxx_std_20`. Bundled spdlog uses the fmt backend (`SPDLOG_USE_STD_FORMAT=OFF`); do not enable `std::format`.

**Optional system packages**: install `-devel` via `bootstrap-centos7.sh`, then configure with `-DPLOUTUS_USE_SYSTEM_LIBS=ON -DPLOUTUS_USE_THIRDPARTY=OFF`. On EL7, system `librabbitmq-devel` may need the `cmake/rabbitmq-c-system-compat` include shim (flat `amqp.h`).

Unit tests use Catch2 v1.x single header only (`fetch-vendor.sh --catch-only`); CI `build-ut/` uses system libs for faster iteration.

## Code style

See [NAMING.md](NAMING.md) for C++ file, type, method, and member conventions.

## Vendor SDK (.so / headers)

Placing broker SDKs under `src/adapters/<name>/<version>/` is required for adapter builds. See **[VENDOR_SDK.md](VENDOR_SDK.md)** (Chinese) for per-adapter version dirs, required `.so` filenames, CMake skip/copy behavior, and `PLOUTUS_BUILD_*` options.

## Adding or updating a vendor adapter

1. Create `<vendor>/` under `src/adapters/` with SDK under a single version directory (e.g. `v6.3.15/`), `md_exchange_t.*` / `td_exchange_t.*` as needed.
2. Add `CMakeLists.txt` using `ploutus_adapter_module()` (see `src/adapters/ctp/CMakeLists.txt`, `src/adapters/rem/CMakeLists.txt`) and list `VENDOR_LIBS` for `.so` files that exist under that version dir.
3. Register `option(PLOUTUS_BUILD_<VENDOR> ...)` in root `CMakeLists.txt` and `add_subdirectory` behind the option; wire linking in `src/python/CMakeLists.txt` if exposed to Python.
4. Expose to Python: assign the next **contiguous** `type` in `src/python/mkt.cpp` (`new_md` / `new_td` `switch`) and matching `mkt.Md.*` / `mkt.Td.*` in `src/python/scripts/mkt.py`; document in [ADAPTERS.md](ADAPTERS.md) § type 速查.
5. Reconfigure with `-DPLOUTUS_BUILD_<VENDOR>=OFF` when the SDK is absent.

Do not commit proprietary SDK binaries unless your team policy allows it; document new layouts in [VENDOR_SDK.md](VENDOR_SDK.md).

Upgrading an existing adapter to a new vendor SDK version (bump `*VER`, rebuild, checklist): see **[ADAPTERS_UPGRADE.md](ADAPTERS_UPGRADE.md)**.

## Python / strategy layer

Production today uses **Python 2.7 + ctypes** → `libc_mod.so`. Planning notes for Python 3 or pybind11 migration: **[PYTHON_MIGRATION.md](PYTHON_MIGRATION.md)**.

## Tests

Catch2 v1.x header (default pin 1.12.2): `bash thirdparty/fetch-vendor.sh --catch-only`.

Test sources live under **`tests/`** in module subdirectories. **Detailed 单测说明** (build-ut workflow, test case list, Catch2 tags, fixtures, filter examples): see **[`tests/README.md`](../tests/README.md)** — the authoritative doc for unit tests.

**Note:** Some `src/core/*.cpp` files exist on disk but are **not** listed in `src/core/CMakeLists.txt` (`broker_t.cpp`, `signal_tester_t.cpp`). See [`src/core/README.md`](../src/core/README.md#未编入-ploutus_core-的源码).

CI builds **`ploutus`** in `build/`, runs Python smoke, then **`ploutus_ut`** in **`build-ut/`** (recommended locally too). See root README § CI.

### Minimal build (CTP-focused)

When you only need CTP and core Python/ZMQ/AMQP, skip less common adapters for faster iteration:

```bash
bash scripts/build-minimal.sh
```

Equivalent to `build-centos7.sh` with `-DPLOUTUS_BUILD_USTP=OFF -DPLOUTUS_BUILD_REM=OFF -DPLOUTUS_BUILD_XTP=OFF -DPLOUTUS_BUILD_SIPUI=OFF -DPLOUTUS_BUILD_REMD=OFF -DPLOUTUS_BUILD_GXMD=OFF -DPLOUTUS_BUILD_GXL2P=OFF -DPLOUTUS_BUILD_USTPL2=OFF -DPLOUTUS_BUILD_DCEL2=OFF`. Pass extra CMake args after the script name.

Vendor prebuilt `.so` files often require **GLIBCXX_3.4.21** (GCC 5+); on CentOS 7 with system `libstdc++` they fail at `ldd`/`dlopen` unless you use devtoolset `LD_LIBRARY_PATH` *and* the vendor binary matches. The OFF flags above avoid linking those adapters into `libc_mod.so`.

For replay/backtest only (no ZMQ/AMQP middleware):

```bash
bash scripts/build-replay.sh
```

Runtime output is always **`${BUILD_DIR:-build}/ploutus/`** (`PLOUTUS_HOME`). Run builds from the repo root with `BUILD_DIR=build`; do not `cd build && bash ../scripts/build-centos7.sh` without setting `BUILD_DIR`, or you get a nested `build/build/` tree.

---

## 相关文档

| 主题 | 文档 |
|------|------|
| **文档总索引（中文）** | [docs/README.md](README.md) |
| **学习路径** | [LEARNING.md](LEARNING.md) |
| **命名规范** | [NAMING.md](NAMING.md) |
| **SDK 放置** | [VENDOR_SDK.md](VENDOR_SDK.md) |
| **SDK 升级** | [ADAPTERS_UPGRADE.md](ADAPTERS_UPGRADE.md) |
| **构建脚本权威** | [scripts/README.md](../scripts/README.md) |
| **单测** | [tests/README.md](../tests/README.md) |
| **排错** | [TROUBLESHOOTING.md](TROUBLESHOOTING.md) |
| **Python 迁移规划** | [PYTHON_MIGRATION.md](PYTHON_MIGRATION.md) |
