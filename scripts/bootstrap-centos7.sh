#!/bin/bash
# Install build dependencies for ploutus on CentOS 7.
# Requires root (yum). After this script, use devtoolset-10 for C++17:
#   scl enable devtoolset-10 bash
#   bash scripts/build-centos7.sh
#
# Default ploutus build is vendored thirdparty (see scripts/build-centos7.sh:
# PLOUTUS_USE_THIRDPARTY=ON, PLOUTUS_USE_SYSTEM_LIBS=OFF, PLOUTUS_USE_SYSTEM_PROTOBUF=OFF).
# jsoncpp/zeromq/rabbitmq-c/protobuf -devel below are for optional system-lib override
# (-DPLOUTUS_USE_SYSTEM_LIBS=ON -DPLOUTUS_USE_THIRDPARTY=OFF), including CI unit-test job.

set -euo pipefail

if [[ "$(id -u)" -ne 0 ]]; then
    echo "Please run as root: sudo $0"
    exit 1
fi

echo "==> Enabling EPEL and SCL repositories..."
yum install -y epel-release centos-release-scl

echo "==> Installing compiler (devtoolset-10, C++17) and build tools..."
yum install -y \
    devtoolset-10-gcc-c++ \
    devtoolset-10-binutils \
    make \
    cmake3 \
    git \
    rpm-build \
    python2-pip \
    python2-devel \
    openssl-devel \
    libcurl-devel \
    libuuid-devel \
    libffi-devel \
    zlib-devel \
    boost-devel \
    protobuf-devel \
    jsoncpp-devel \
    zeromq-devel \
    librabbitmq-devel \
    libpcap \
    libpcap-devel \
    libtool \
    pkgconfig \
    autoconf \
    automake

echo "==> libpcap soname (libpcap.so.0.8 for vendor libs)..."
bash "$(dirname "$0")/fix-libpcap-soname.sh"

echo "==> Ensuring CMake >= 3.22 (required by rabbitmq-c 0.14.0)..."
_need_cmake=
if command -v cmake &>/dev/null; then
    _ver="$(cmake --version | awk '/version/ {print $3}')"
    if [[ "$(printf '%s\n' "3.22" "$_ver" | sort -V | head -1)" != "3.22" ]]; then
        _need_cmake=1
    fi
else
    _need_cmake=1
fi
if [[ -n "${_need_cmake}" ]]; then
  pip2 install --upgrade 'pip<21' || pip2 install --upgrade pip
  pip2 install 'cmake>=3.22'
fi
if ! command -v cmake &>/dev/null; then
    ln -sf /usr/bin/cmake3 /usr/bin/cmake 2>/dev/null || true
fi

echo "==> Python packages..."
pip2 install --upgrade 'pip<21' || pip2 install --upgrade pip
pip2 install pyzmq
# symbol_info_process.py (optional tooling) needs numpy and pandas
if ! yum install -y python2-numpy 2>/dev/null; then
    pip2 install 'numpy<1.17' || pip2 install numpy
fi
if ! yum install -y python-pandas 2>/dev/null; then
    pip2 install 'pandas<0.25' || pip2 install pandas
fi

echo ""
echo "Done. Before building:"
echo "  scl enable devtoolset-10 bash"
echo "  cd $(dirname "$0")/.. && bash scripts/build-centos7.sh"
echo ""
echo "Default build: vendored jsoncpp / zeromq / rabbitmq-c / protobuf (scripts/build-centos7.sh;"
echo "  auto-runs thirdparty/fetch-vendor.sh for missing trees). Logging always uses bundled spdlog."
echo "Fresh clone (optional prefetch): bash thirdparty/fetch-vendor.sh --spdlog-only"
echo "System package override: -DPLOUTUS_USE_SYSTEM_LIBS=ON -DPLOUTUS_USE_THIRDPARTY=OFF"
echo "  (yum -devel packages above; CI build-ut/ uses this mode)."
echo "Catch2 (unit tests): bash thirdparty/fetch-vendor.sh --catch-only"
echo "  or: bash scripts/build-centos7.sh -DPLOUTUS_BUILD_TESTS=ON"
echo "CMake >= 3.22 is required (pip install 'cmake>=3.22' if cmake3 is too old)."
echo ""
echo "Or export toolset for CMake:"
echo "  export PLOUTUS_TOOLSET_ROOT=/opt/rh/devtoolset-10"
