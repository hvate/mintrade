#!/bin/bash
# Faster dev build: CTP + core Python/ZMQ/AMQP; skip vendor adapters whose prebuilt
# .so require GLIBCXX_3.4.21+ (gxmd, ustpl2, dcel2, gxl2p/cffexl2, oescap, oes,
# sipui, remd, ustp, dfitc, rem, xtp on CentOS 7 system libstdc++).
# Output: ${BUILD_DIR:-build}/ploutus/  (set BUILD_DIR=build; avoid cd build && build)
# Usage: bash scripts/build-minimal.sh [extra cmake args...]
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"

_MINIMAL_OFF=(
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

exec bash "${ROOT}/scripts/build-centos7.sh" "${_MINIMAL_OFF[@]}" "$@"
