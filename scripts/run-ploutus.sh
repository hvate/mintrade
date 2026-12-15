#!/bin/bash
# Run ploutus Python examples with correct LD_LIBRARY_PATH and devtoolset libstdc++.
# Usage:
#   bash scripts/run-ploutus.sh python2 src/examples/python/backtest/replay.py
#   source scripts/run-ploutus.sh   # export env only, then run commands in this shell
set -eo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PLOUTUS_HOME="${PLOUTUS_HOME:-${ROOT}/build/ploutus}"

# devtoolset-10 (or override via PLOUTUS_TOOLSET_ROOT) for libstdc++.so.6
if [[ -z "${PLOUTUS_TOOLSET_ROOT:-}" ]]; then
    if [[ -d /opt/rh/devtoolset-10 ]]; then
        PLOUTUS_TOOLSET_ROOT="/opt/rh/devtoolset-10"
    elif [[ -d /opt/rh/devtoolset-7 ]]; then
        PLOUTUS_TOOLSET_ROOT="/opt/rh/devtoolset-7"
    fi
fi
if [[ -n "${PLOUTUS_TOOLSET_ROOT:-}" ]] && [[ -x "${PLOUTUS_TOOLSET_ROOT}/root/usr/bin/g++" ]]; then
    export PATH="${PLOUTUS_TOOLSET_ROOT}/root/usr/bin:${PATH}"
fi

_extra_path="${PLOUTUS_HOME}"
if [[ -n "${PLOUTUS_TOOLSET_ROOT:-}" ]]; then
    _ts_lib="${PLOUTUS_TOOLSET_ROOT}/root/usr/lib64"
    if [[ -d "${_ts_lib}" ]]; then
        _extra_path="${_extra_path}:${_ts_lib}"
    fi
fi
# libc_mod / CTP demos link libthost*_se.so; build/ploutus gets lib*.so symlinks via ploutus_vendor_libs.
_ctp_lib="${PLOUTUS_CTP_LIB:-${ROOT}/src/adapters/ctp/v6.3.15/lib}"
if [[ -d "${_ctp_lib}" ]]; then
    _extra_path="${_extra_path}:${_ctp_lib}"
fi
export PLOUTUS_HOME
export LD_LIBRARY_PATH="${_extra_path}${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"

if [[ ! -f "${PLOUTUS_HOME}/libc_mod.so" ]]; then
    echo "run-ploutus: ${PLOUTUS_HOME}/libc_mod.so not found; build first: bash scripts/build-centos7.sh" >&2
    exit 1
fi

if [[ $# -eq 0 ]]; then
    echo "PLOUTUS_HOME=${PLOUTUS_HOME}"
    echo "LD_LIBRARY_PATH=${LD_LIBRARY_PATH}"
    echo "Run: bash scripts/run-ploutus.sh python2 src/examples/python/<script>.py"
    return 0 2>/dev/null || exit 0
fi

exec "$@"
