# mintrade — repo-level static libraries

**Ploutus static archives are written here** (`PLOUTUS_LIBS_DIR` / `CMAKE_ARCHIVE_OUTPUT_DIRECTORY`). See [`cmake/PloutusCommon.cmake`](../cmake/PloutusCommon.cmake).

## Layout

| Location | Contents |
|----------|----------|
| **`libs/`** (this directory) | Static libraries: `libploutus_core.a`, `libploutus_live.a`, `libploutus_backtest.a`, the combined `libploutus.a`, adapter archives (`libctp.a`, …) |
| **`build/ploutus/`** | Runtime artifacts: `libc_mod.so`, vendor `.so` copies, Python package tree |

Shared libraries and executables use `PLOUTUS_RUNTIME_DIR` (`build/ploutus/` by default).

## Git

Built `.a` files are ignored (see root [`.gitignore`](../.gitignore)). Only this README is tracked.
