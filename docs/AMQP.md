# RabbitMQ 与 ploutus AMQP 行情

本文说明 CentOS 7 上 RabbitMQ 的安装与健康检查，以及 ploutus 如何通过 AMQP 将 CTP 等行情源转发到 Python 示例（`amqsvr.py` / `amqmd.py`）。

## 在 ploutus 中的用途

- **amqsvr.py**：`mkt.AmqSvr` 连接上游行情（示例为 CTP `mkt.Md`），经 `src/middleware/amqp/` 将 tick 发布到 RabbitMQ（默认 `amq.topic` 等 exchange）。
- **amqmd.py**：`mkt.AmqMd` 订阅同一 broker，用 `prc.TickDumper` 等写入本地库（示例 `db.FileSysDb("amq_futures")`）。
- **实现位置**：`src/middleware/amqp/`（`channel_t`、`md_server_t`、`md_exchange_t`），链接 **rabbitmq-c**（默认 vendored `thirdparty/rabbitmq-c-0.14.0`；可选系统 `librabbitmq-devel`）。

## 构建前提

根目录 `CMakeLists.txt`：

```cmake
option(PLOUTUS_BUILD_AMQP "Build RabbitMQ market-data server" ON)
```

- 默认 **ON**；需能找到 **librabbitmq**，否则 CMake 会 `WARNING` 并关闭 AMQP。
- **默认构建**使用 vendored **rabbitmq-c 0.14.0**（`PLOUTUS_USE_THIRDPARTY=ON`，需 CMake ≥ 3.22）；`build-centos7.sh` 会自动 `fetch-vendor` 缺失树。
- **系统包覆盖**：`-DPLOUTUS_USE_SYSTEM_LIBS=ON -DPLOUTUS_USE_THIRDPARTY=OFF` 时链接 `librabbitmq-devel`。CentOS 7 系统头为扁平 `amqp.h`（非 `rabbitmq-c/amqp.h`），CMake 会通过 [`cmake/rabbitmq-c-system-compat`](../cmake/rabbitmq-c-system-compat) 注入 include shim。
- 仅回放、不需要 ZMQ/AMQP 时可用 `scripts/build-replay.sh`（见 `TODO.md` / `CONTRIBUTING.md`）。

## CentOS 7 安装（未安装时）

本机若未安装，可按 EPEL 安装（与当前环境一致）：

```bash
sudo yum install -y epel-release
sudo yum install -y rabbitmq-server librabbitmq-devel
sudo systemctl enable rabbitmq-server
sudo systemctl start rabbitmq-server
# 可选：Web 管理界面
sudo rabbitmq-plugins enable rabbitmq_management
```

官方新版仓库见 [RabbitMQ 安装文档](https://www.rabbitmq.com/docs/install-rpm)；EPEL 3.3.x 较老但足以跑本仓库示例。

## 启停服务

```bash
sudo systemctl start rabbitmq-server
sudo systemctl stop rabbitmq-server
sudo systemctl restart rabbitmq-server
sudo systemctl status rabbitmq-server
# 或：sudo service rabbitmq-server status
```

## 健康检查（建议命令）

在 **2026-05-28** 对本机检查结果（供对照；你环境可能不同）：

| 检查项 | 结果 |
|--------|------|
| 二进制 | `/usr/sbin/rabbitmq-server`, `/usr/sbin/rabbitmqctl` |
| RPM | `rabbitmq-server-3.3.5-34.el7`（@epel），`librabbitmq-devel-0.8.0-3.el7` |
| 服务 | `active (running)`，`enabled` |
| `rabbitmqctl status` | 节点 `rabbit@localhost`，`{alarms,[]}`，无告警 |
| AMQP 端口 | `*:5672` 监听（`ss -tlnp \| grep 5672`） |
| 管理端口 | `*:15672`（`curl -s -o /dev/null -w "%{http_code}" http://127.0.0.1:15672/` → **200**） |
| 用户 / vhost | 用户含 `guest`、`huo001`；vhost `/` |
| Python pika | **未安装**（不影响 ploutus；C++ 经 rabbitmq-c 连接） |

常用命令：

```bash
which rabbitmq-server rabbitmqctl
rpm -qa | grep -i rabbit
rabbitmqctl status
rabbitmqctl list_users
rabbitmqctl list_vhosts
ss -tlnp | grep -E '5672|15672'
```

期望：`status` 中 `running_applications` 含 `rabbit`，`listeners` 含 `{amqp,5672,...}`；连接被拒绝时先确认 `systemctl status` 与防火墙。

## 示例连接参数

`src/examples/python/live/amqsvr.py` / `amqmd.py` 中 RabbitMQ 相关字段（请按环境修改，勿提交真实 CTP 密码）：

| 参数 | 示例值 |
|------|--------|
| host | `localhost`（`channel_t` 支持 `host/vhost` 形式，如 `localhost/myvhost`） |
| port | `5672` |
| user / password | `guest` / `guest` |
| vhost | 默认 `/`（未在 Python 里单独写时由 host 解析） |

上游 CTP 在 `amqsvr.py` 里单独配置（`ip`、`broker`、`user`、`password` 等），与 RabbitMQ 无关。

## 运行示例

先完成 ploutus 构建，再：

```bash
# 终端 1：行情转发到 RabbitMQ（需可连通的 CTP 或改为你的 Md）
bash scripts/run-ploutus.sh python2 src/examples/python/live/amqsvr.py

# 终端 2：从 RabbitMQ 落盘（需 instrs.txt）
bash scripts/run-ploutus.sh python2 src/examples/python/live/amqmd.py
```

仅导出环境：`source scripts/run-ploutus.sh`（见脚本注释）。

## 常见错误

| 现象 | 可能原因 | 处理 |
|------|----------|------|
| `version GLIBCXX_3.4.21' not found` | 系统 libstdc++ 过旧 | 用 `scripts/run-ploutus.sh`（会加 devtoolset `lib64`） |
| `libc_mod.so not found` | 未构建 | `bash scripts/build-centos7.sh` |
| `Connection refused` :5672 | RabbitMQ 未启动或端口未监听 | `systemctl start rabbitmq-server`，查 `ss -tlnp` |
| `Logging in` / `Opening TCP socket` 失败 | 账号、vhost、防火墙 | `rabbitmqctl list_users`，核对 guest 是否允许远程（生产勿用 guest） |
| 运行时段错误 | `.so` 路径或 CTP 库缺失 | 检查 `LD_LIBRARY_PATH`、`PLOUTUS_CTP_LIB`（见 `run-ploutus.sh`） |
| CMake 无 AMQP | 缺 librabbitmq | 运行 `bash thirdparty/fetch-vendor.sh --rabbitmq-only` 后重编；或 `-DPLOUTUS_USE_SYSTEM_LIBS=ON` 安装 `librabbitmq-devel`；或 `-DPLOUTUS_BUILD_AMQP=OFF` 仅核心构建 |

日志：`/var/log/rabbitmq/rabbit@localhost.log`。

## 相关文档

| 主题 | 文档 / 路径 |
|------|-------------|
| **ZMQ 对照** | [ZMQ.md](ZMQ.md) |
| **通信模型** | [SENDER_RECEPTOR.md](SENDER_RECEPTOR.md) |
| **Protobuf 消息** | [PROTOBUF.md](PROTOBUF.md) |
| **构建与贡献** | [CONTRIBUTING.md](CONTRIBUTING.md)、[scripts/README.md](../scripts/README.md) |
| **SDK 与适配器** | [VENDOR_SDK.md](VENDOR_SDK.md)、[ADAPTERS.md](ADAPTERS.md) |
| **学习路径** | [LEARNING.md](LEARNING.md) |
| **文档总索引** | [docs/README.md](README.md) |

示例：`src/examples/python/live/amqsvr.py`、`amqmd.py`；中间件：`src/middleware/amqp/`。
