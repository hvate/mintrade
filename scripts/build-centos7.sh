#!/bin/bash
# Configure and build ploutus with CMake on CentOS 7.
# Default: devtoolset-10 (GCC 10, C++17), vendored thirdparty libs (override with -DPLOUTUS_USE_SYSTEM_LIBS=ON).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-${ROOT}/build}"
# Anchor relative BUILD_DIR to repo root (avoid cd build && BUILD_DIR=build → build/build/)
if [[ "${BUILD_DIR}" != /* ]]; then
    BUILD_DIR="${ROOT}/${BUILD_DIR#./}"
fi
case "${BUILD_DIR}" in
    "${ROOT}/build/build"|"${ROOT}/build/build/"*)
        echo "ERROR: BUILD_DIR resolves to nested ${ROOT}/build/build/. Run from repo root:" >&2
        echo "  cd ${ROOT} && bash scripts/build-centos7.sh" >&2
        echo "  or: BUILD_DIR=${ROOT}/build bash scripts/build-centos7.sh" >&2
        exit 1
        ;;
esac
BUILD_TYPE="${BUILD_TYPE:-Release}"
JOBS="${JOBS:-$(nproc 2>/dev/null || echo 4)}"

# Toolset: devtoolset-10 (GCC 10, full C++17) preferred; devtoolset-7 fallback; override with PLOUTUS_TOOLSET_ROOT
if [[ -z "${PLOUTUS_TOOLSET_ROOT:-}" ]]; then
    if [[ -x /opt/rh/devtoolset-10/root/usr/bin/g++ ]]; then
        export PLOUTUS_TOOLSET_ROOT="/opt/rh/devtoolset-10"
    elif [[ -x /opt/rh/devtoolset-7/root/usr/bin/g++ ]]; then
        export PLOUTUS_TOOLSET_ROOT="/opt/rh/devtoolset-7"
        echo "WARNING: devtoolset-7 (GCC 7) may not fully support C++17; install devtoolset-10 (yum install devtoolset-10-gcc-c++ devtoolset-10-binutils)" >&2
    fi
fi

if [[ -z "${CC:-}" ]] && [[ -n "${PLOUTUS_TOOLSET_ROOT:-}" ]] && [[ -x "${PLOUTUS_TOOLSET_ROOT}/root/usr/bin/g++" ]]; then
    export PATH="${PLOUTUS_TOOLSET_ROOT}/root/usr/bin:${PATH}"
fi

TOOLCHAIN_ARG=()
if [[ -n "${PLOUTUS_TOOLSET_ROOT:-}" ]]; then
    _ts_name="$(basename "${PLOUTUS_TOOLSET_ROOT}")"
    _tc="${ROOT}/cmake/toolchains/centos7-${_ts_name}.cmake"
    if [[ -f "${_tc}" ]]; then
        TOOLCHAIN_ARG=(-DCMAKE_TOOLCHAIN_FILE="${_tc}")
    else
        TOOLCHAIN_ARG=(-DCMAKE_TOOLCHAIN_FILE="${ROOT}/cmake/toolchains/centos7-devtoolset.cmake")
    fi
fi

# Vendored thirdparty by default (zeromq, rabbitmq-c, protobuf); spdlog and simdjson always bundled
# Vendor adapters whose prebuilt .so need GLIBCXX_3.4.21+ are OFF on CentOS 7 (enable with -DPLOUTUS_BUILD_*=ON)
CMAKE_EXTRA=(
    -DPLOUTUS_USE_SYSTEM_LIBS=OFF
    -DPLOUTUS_USE_THIRDPARTY=ON
    -DPLOUTUS_USE_SYSTEM_PROTOBUF=OFF
    -DPLOUTUS_BUILD_ZMQ=ON
    -DPLOUTUS_BUILD_AMQP=ON
    -DPLOUTUS_BUILD_GXMD=OFF
    -DPLOUTUS_BUILD_GXL2P=OFF
    -DPLOUTUS_BUILD_USTPL2=OFF
    -DPLOUTUS_BUILD_DCEL2=OFF
    -DPLOUTUS_BUILD_OESCAP=OFF
)

if command -v ccache &>/dev/null; then
    CMAKE_EXTRA+=(
        -DCMAKE_CXX_COMPILER_LAUNCHER=ccache
        -DCMAKE_C_COMPILER_LAUNCHER=ccache
    )
    echo "==> Using ccache for C/C++ compilation"
else
    echo "Tip: install ccache for faster rebuilds (yum install ccache)" >&2
fi

_vendored=0
_build_tests=0
for _arg in "${CMAKE_EXTRA[@]}" "$@"; do
    case "${_arg}" in
        *PLOUTUS_USE_THIRDPARTY=ON*|*PLOUTUS_USE_SYSTEM_LIBS=OFF*)
            _vendored=1
            ;;
        *PLOUTUS_BUILD_TESTS=ON*)
            _build_tests=1
            ;;
    esac
done
if [[ ! -d "${ROOT}/thirdparty/spdlog-1.15.0" ]] && [[ ! -L "${ROOT}/thirdparty/spdlog" ]] \
   && [[ ! -d "${ROOT}/thirdparty/spdlog" ]]; then
    echo "==> Bundled spdlog missing; running fetch-vendor.sh --spdlog-only ..."
    bash "${ROOT}/thirdparty/fetch-vendor.sh" --spdlog-only
fi
if [[ ! -f "${ROOT}/thirdparty/simdjson-5.4.1/simdjson.cpp" ]]; then
    echo "==> Bundled simdjson missing; running fetch-vendor.sh --simdjson-only ..."
    bash "${ROOT}/thirdparty/fetch-vendor.sh" --simdjson-only
fi

if [[ "${_build_tests}" -eq 1 ]]; then
    if [[ ! -f "${ROOT}/thirdparty/catch-1.12.2/catch.hpp" ]]; then
        echo "==> Catch2 header missing; running fetch-vendor.sh --catch-only ..."
        bash "${ROOT}/thirdparty/fetch-vendor.sh" --catch-only
    fi
fi
if [[ "${_vendored}" -eq 1 ]]; then
    _fetch_vendor="${ROOT}/thirdparty/fetch-vendor.sh"
    _ensure_vendor() {
        local dir="$1"
        local flag="$2"
        if [[ ! -d "${ROOT}/thirdparty/${dir}" ]]; then
            echo "==> Vendored ${dir} missing; running fetch-vendor.sh ${flag} ..."
            bash "${_fetch_vendor}" "${flag}"
        fi
    }
    _ensure_vendor "zeromq-4.1.6" --zeromq-only
    _ensure_vendor "protobuf-2.6.1" --protobuf-only
    _ensure_vendor "rabbitmq-c-0.14.0" --rabbitmq-only
fi

# rabbitmq-c 0.14.0 needs CMake >= 3.22; prefer cmake over cmake3 (3.17 on EL7)
CMAKE_BIN="${CMAKE:-cmake}"
if ! "${CMAKE_BIN}" --version 2>/dev/null | head -1 | grep -qE '3\.(2[2-9]|[3-9][0-9])'; then
    if command -v cmake &>/dev/null && cmake --version 2>/dev/null | head -1 | grep -qE '3\.(2[2-9]|[3-9][0-9])'; then
        CMAKE_BIN=cmake
    else
        echo "WARNING: CMake >= 3.22 required for rabbitmq-c; found: $(${CMAKE_BIN} --version 2>/dev/null | head -1)" >&2
    fi
fi

mkdir -p "${BUILD_DIR}"
cd "${BUILD_DIR}"

"${CMAKE_BIN}" "${ROOT}" \
    -DCMAKE_BUILD_TYPE="${BUILD_TYPE}" \
    "${TOOLCHAIN_ARG[@]}" \
    "${CMAKE_EXTRA[@]}" \
    "$@"

cmake --build . --target ploutus -j "${JOBS}"

# Post-build sanity: middleware targets should exist when ZMQ/AMQP are enabled and found
if grep -q '^ZMQ_FOUND:INTERNAL=1' CMakeCache.txt 2>/dev/null; then
    if ! grep -q '^PLOUTUS_BUILD_ZMQ:BOOL=ON' CMakeCache.txt 2>/dev/null || [[ ! -d middleware/zmq ]]; then
        echo "WARNING: libzmq found but zmq_svr was not built (check PLOUTUS_BUILD_ZMQ / CMake log)" >&2
    fi
fi
if grep -q '^RABBITMQ_FOUND:INTERNAL=1' CMakeCache.txt 2>/dev/null; then
    if ! grep -q '^PLOUTUS_BUILD_AMQP:BOOL=ON' CMakeCache.txt 2>/dev/null || [[ ! -d middleware/amqp ]]; then
        echo "WARNING: librabbitmq found but amqp_svr was not built (check PLOUTUS_BUILD_AMQP / CMake log)" >&2
    fi
fi

echo "==> libpcap soname (local ploutus symlink; system link if root)..."
bash "${ROOT}/scripts/fix-libpcap-soname.sh" || true

echo ""
echo "Build complete. Runtime bundle:"
echo "  ${BUILD_DIR}/ploutus/"
echo ""
echo "Install Python package (from build dir):"
echo "  cd ${BUILD_DIR} && python2 setup.py install --force"
