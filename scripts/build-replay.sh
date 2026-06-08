#!/bin/bash
# Replay / backtest build: core + CTP only (no ZMQ/AMQP servers, no vendor adapters).
# Same GLIBCXX-safe adapter OFF set as build-minimal.sh; also skips middleware.
# Output: ${BUILD_DIR:-build}/ploutus/
# Usage: bash scripts/build-replay.sh [extra cmake args...]
#
# Middleware C++ demos (demo_amqmd, demo_amqsvr, demo_zmqmd, demo_zmqsvr, …) are NOT
# built here: PLOUTUS_BUILD_AMQP=OFF and PLOUTUS_BUILD_ZMQ=OFF (see src/examples/cpp/CMakeLists.txt).
# To build demo_amqmd, reconfigure with AMQP on, then build the target:
#   bash scripts/build-replay.sh -DPLOUTUS_BUILD_AMQP=ON
#   cmake --build "${BUILD_DIR:-build}" --target demo_amqmd -j
# Default vendored build: rabbitmq-c from thirdparty/; system override needs librabbitmq-devel (yum). See src/examples/cpp/README.md.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"

_REPLAY_OFF=(
    -DPLOUTUS_BUILD_CPP_EXAMPLES=ON
    -DPLOUTUS_BUILD_ZMQ=OFF
    -DPLOUTUS_BUILD_AMQP=OFF
    -DPLOUTUS_BUILD_USTP=OFF
    -DPLOUTUS_BUILD_DFITC=OFF
    -DPLOUTUS_BUILD_REM=OFF
    -DPLOUTUS_BUILD_XTP=OFF
    -DPLOUTUS_BUILD_OES=OFF
    -DPLOUTUS_BUILD_OESCAP=OFF
    -DPLOUTUS_BUILD_SIPUI=OFF
    -DPLOUTUS_BUILD_REMD=OFF
    -DPLOUTUS_BUILD_GXMD=OFF
    -DPLOUTUS_BUILD_GXL2P=OFF
    -DPLOUTUS_BUILD_USTPL2=OFF
    -DPLOUTUS_BUILD_DCEL2=OFF
)

exec bash "${ROOT}/scripts/build-centos7.sh" "${_REPLAY_OFF[@]}" "$@"
