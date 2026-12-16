# REM 原生 SDK 样例

`rem_trade_demo.cpp` 演示直接调用 REM `EesTraderApi`（`EESTraderEvent` 回调、连接与登录），**不**经过 ploutus `libc_mod`，也未纳入主工程 CMake。

与 Python 联调示例 `src/examples/python/adapters/rem_trade.py` 互补：后者走 ploutus 绑定；本文件用于对照厂商 C++ API。

## 单独编译（示例）

在仓库根目录，按本机 REM 库路径调整：

```bash
g++ -std=c++11 -o rem_trade_demo \
  src/adapters/rem/demo/rem_trade_demo.cpp \
  -I src/adapters/rem/v2.0.3.51/include \
  -L src/adapters/rem/v2.0.3.51/lib \
  -lEESTraderApi -Wl,-rpath,'$ORIGIN/../v2.0.3.51/lib'
```

运行前需将 `libEESTraderApi.so` 等放入 `LD_LIBRARY_PATH`，或安装于系统库路径。脚本内 front/账号为历史联调占位，请勿用于生产。
