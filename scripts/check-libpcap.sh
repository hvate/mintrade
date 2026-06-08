#!/bin/bash
# Check libpcap availability for gxl2p/oescap vendor libs (libpcap.so.0.8 soname).
# Usage: bash scripts/check-libpcap.sh [--warn-only] [--fix]
#   --warn-only: exit 0 on warnings (CI)
#   --fix: run scripts/fix-libpcap-soname.sh before checking
set -euo pipefail

_WARN_ONLY=0
_FIX=0
while [[ $# -gt 0 ]]; do
    case "$1" in
        --warn-only) _WARN_ONLY=1 ;;
        --fix) _FIX=1 ;;
        *) echo "Unknown option: $1" >&2; exit 2 ;;
    esac
    shift
done

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
RUNTIME="${PLOUTUS_HOME:-${ROOT}/build/ploutus}"

if [[ ${_FIX} -eq 1 ]]; then
    bash "${ROOT}/scripts/fix-libpcap-soname.sh"
fi

_ok=0
_warn=0

check_soname() {
    local name="$1"
    if ldconfig -p 2>/dev/null | grep -q "${name}"; then
        echo "OK: ${name} found (ldconfig)"
        return 0
    fi
    for d in /usr/lib64 /usr/lib "${LD_LIBRARY_PATH:-}"; do
        [[ -z "${d}" ]] && continue
        IFS=':' read -ra _dirs <<< "${d}"
        for _d in "${_dirs[@]}"; do
            if [[ -e "${_d}/${name}" ]] || [[ -L "${_d}/${name}" ]]; then
                echo "OK: ${_d}/${name}"
                return 0
            fi
        done
    done
    return 1
}

echo "==> libpcap soname check (CentOS 7: yum install libpcap)"
if check_soname "libpcap.so.1"; then
    :
else
    echo "WARN: libpcap.so.1 not found; run: sudo bash scripts/bootstrap-centos7.sh" >&2
    _warn=1
fi

if check_soname "libpcap.so.0.8"; then
    :
else
    echo "WARN: libpcap.so.0.8 not found (some vendor .so need this soname)." >&2
    echo "      Fix: bash scripts/fix-libpcap-soname.sh   # or: bash scripts/check-libpcap.sh --fix" >&2
    _warn=1
fi

for _lib in libcffexl2_api.so liboescap_api.so; do
    _path="${RUNTIME}/${_lib}"
    if [[ ! -f "${_path}" ]]; then
        continue
    fi
    echo "==> ldd ${_path}"
    if ldd "${_path}" 2>&1 | grep -q 'libpcap.so.0.8.*not found'; then
        echo "WARN: ${_lib} needs libpcap.so.0.8" >&2
        _warn=1
    else
        echo "OK: ${_lib} libpcap dependency satisfied or N/A"
        _ok=1
    fi
done

if [[ ${_warn} -ne 0 ]]; then
    if [[ ${_WARN_ONLY} -eq 1 ]]; then
        echo "libpcap check completed with warnings (--warn-only)."
        exit 0
    fi
    exit 1
fi
echo "libpcap check passed."
exit 0
