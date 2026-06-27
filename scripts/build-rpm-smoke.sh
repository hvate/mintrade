#!/bin/bash
# Smoke-build Python bdist_rpm after a normal ploutus compile (no extra vendor SDK).
# Requires: bootstrap-centos7.sh (rpm-build, python2-devel), devtoolset-10, existing build/ploutus/.
# Usage: bash scripts/build-rpm-smoke.sh [extra cmake args...]
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-${ROOT}/build}"
if [[ "${BUILD_DIR}" != /* ]]; then
    BUILD_DIR="${ROOT}/${BUILD_DIR#./}"
fi

if [[ ! -f "${BUILD_DIR}/ploutus/libc_mod.so" ]]; then
    echo "ERROR: ${BUILD_DIR}/ploutus/libc_mod.so missing — run scripts/build-centos7.sh (or build-minimal.sh) first" >&2
    exit 1
fi

if [[ -z "${PLOUTUS_TOOLSET_ROOT:-}" ]] && [[ -x /opt/rh/devtoolset-10/root/usr/bin/g++ ]]; then
    export PLOUTUS_TOOLSET_ROOT="/opt/rh/devtoolset-10"
fi
if [[ -n "${PLOUTUS_TOOLSET_ROOT:-}" ]] && [[ -x "${PLOUTUS_TOOLSET_ROOT}/root/usr/bin/g++" ]]; then
    export PATH="${PLOUTUS_TOOLSET_ROOT}/root/usr/bin:${PATH}"
fi

CMAKE_BIN="${CMAKE:-cmake}"
if ! command -v "${CMAKE_BIN}" &>/dev/null; then
    CMAKE_BIN=cmake3
fi

cd "${BUILD_DIR}"
"${CMAKE_BIN}" "${ROOT}" -DPLOUTUS_BUILD_RPM=ON "$@"
"${CMAKE_BIN}" --build . --target ploutus_rpm -j"${JOBS:-$(nproc 2>/dev/null || echo 4)}"

_rpm_count="$(find "${BUILD_DIR}/dist" -maxdepth 1 -name '*.rpm' 2>/dev/null | wc -l)"
if [[ "${_rpm_count}" -lt 1 ]]; then
    echo "ERROR: no .rpm under ${BUILD_DIR}/dist/" >&2
    exit 1
fi

echo "==> RPM smoke OK:"
ls -la "${BUILD_DIR}/dist/"*.rpm
