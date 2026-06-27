#!/bin/bash
# Install a ploutus bdist_rpm artifact into a disposable root and run import smoke tests.
# Requires: rpm, python2, an existing build/dist/ploutus-*.x86_64.rpm (not .src / debuginfo).
# Usage: bash scripts/verify-rpm-install.sh [build-dir]
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${1:-${BUILD_DIR:-${ROOT}/build}}"
if [[ "${BUILD_DIR}" != /* ]]; then
    BUILD_DIR="${ROOT}/${BUILD_DIR#./}"
fi

if [[ -z "${PLOUTUS_TOOLSET_ROOT:-}" ]] && [[ -x /opt/rh/devtoolset-10/root/usr/bin/g++ ]]; then
    export PLOUTUS_TOOLSET_ROOT="/opt/rh/devtoolset-10"
fi

_rpm_file=""
while IFS= read -r _candidate; do
    _rpm_file="${_candidate}"
    break
done < <(find "${BUILD_DIR}/dist" -maxdepth 1 -type f -name 'ploutus-*.rpm' \
    ! -name '*.src.rpm' ! -name '*debuginfo*' 2>/dev/null | sort)

if [[ -z "${_rpm_file}" ]] || [[ ! -f "${_rpm_file}" ]]; then
    echo "ERROR: no binary ploutus RPM under ${BUILD_DIR}/dist/" >&2
    exit 1
fi

INSTALL_ROOT="${INSTALL_ROOT:-/tmp/ploutus-rpm-verify}"
rm -rf "${INSTALL_ROOT}"
mkdir -p "${INSTALL_ROOT}/var/lib/rpm"

echo "==> Installing ${_rpm_file} into ${INSTALL_ROOT}"
rpm -ivh --nodeps --root "${INSTALL_ROOT}" --dbpath "${INSTALL_ROOT}/var/lib/rpm" "${_rpm_file}"

SITE="${INSTALL_ROOT}/usr/lib/python2.7/site-packages"
PKG="${SITE}/ploutus"
if [[ ! -d "${PKG}" ]]; then
    echo "ERROR: expected package dir ${PKG} missing after install" >&2
    exit 1
fi

# bdist_rpm package_data copies *.so but drops versioned symlinks (libspdlog.so.1.15, etc.).
_fix_so_link() {
    local _base="$1"
    shift
    local _target
    for _target in "$@"; do
        if [[ -f "${_base}" ]] && [[ ! -e "${_target}" ]]; then
            ln -sf "$(basename "${_base}")" "${_target}"
        fi
    done
}

(
    cd "${PKG}"
    chmod +x libc_mod.so *.so 2>/dev/null || true
    _fix_so_link libspdlog.so libspdlog.so.1.15 libspdlog.so.1.15.0
    _fix_so_link librabbitmq.so librabbitmq.so.4
)

export PYTHONPATH="${SITE}"
_ld="${PKG}"
if [[ -n "${PLOUTUS_TOOLSET_ROOT:-}" ]] && [[ -d "${PLOUTUS_TOOLSET_ROOT}/root/usr/lib64" ]]; then
    _ld="${_ld}:${PLOUTUS_TOOLSET_ROOT}/root/usr/lib64"
fi
export LD_LIBRARY_PATH="${_ld}${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"

echo "==> Import smoke (site-packages: ${PKG})"
python2 -c "
import ploutus
import ploutus.ver
print('OK: import ploutus', ploutus.ver.VERSION)
"

python2 -c "
import ploutus.c_mod
print('OK: ploutus.c_mod / libc_mod loaded')
"

echo "==> RPM install verify OK"
