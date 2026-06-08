#!/bin/bash
# Create libpcap.so.0.8 soname symlinks for gxl2p/oescap vendor libs.
# Usage: bash scripts/fix-libpcap-soname.sh
#   System: /lib64/libpcap.so.0.8 -> /lib64/libpcap.so.1 (needs root)
#   Local:  ${PLOUTUS_HOME}/libpcap.so.0.8 -> /lib64/libpcap.so.1 (for LD_LIBRARY_PATH)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PLOUTUS_HOME="${PLOUTUS_HOME:-${ROOT}/build/ploutus}"

SYS_LIB1="/lib64/libpcap.so.1"
SYS_LIB08="/lib64/libpcap.so.0.8"
LOCAL_LIB08="${PLOUTUS_HOME}/libpcap.so.0.8"

if [[ ! -e "${SYS_LIB1}" ]] && [[ ! -L "${SYS_LIB1}" ]]; then
    echo "WARN: ${SYS_LIB1} not found; install libpcap (yum install libpcap or bootstrap-centos7.sh)" >&2
    exit 0
fi

if [[ -e "${SYS_LIB08}" ]] || [[ -L "${SYS_LIB08}" ]]; then
    echo "OK: ${SYS_LIB08} already exists"
elif [[ "$(id -u)" -eq 0 ]]; then
    ln -sf "${SYS_LIB1}" "${SYS_LIB08}"
    echo "==> Created ${SYS_LIB08} -> ${SYS_LIB1}"
else
    echo "SKIP: ${SYS_LIB08} missing (need root: sudo bash scripts/fix-libpcap-soname.sh)" >&2
fi

mkdir -p "${PLOUTUS_HOME}"
if [[ -e "${LOCAL_LIB08}" ]] || [[ -L "${LOCAL_LIB08}" ]]; then
    echo "OK: ${LOCAL_LIB08} already exists"
else
    ln -sf "${SYS_LIB1}" "${LOCAL_LIB08}"
    echo "==> Created ${LOCAL_LIB08} -> ${SYS_LIB1}"
fi

exit 0
