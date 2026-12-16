# CentOS 7 + devtoolset-10 (GCC 10)
# Usage: cmake -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/centos7-devtoolset-10.cmake ...

set(PLOUTUS_TOOLSET_ROOT "/opt/rh/devtoolset-10" CACHE PATH "Red Hat devtoolset root")

set(CMAKE_C_COMPILER "${PLOUTUS_TOOLSET_ROOT}/root/usr/bin/gcc")
set(CMAKE_CXX_COMPILER "${PLOUTUS_TOOLSET_ROOT}/root/usr/bin/g++")
set(CMAKE_AR "${PLOUTUS_TOOLSET_ROOT}/root/usr/bin/ar")
set(CMAKE_RANLIB "${PLOUTUS_TOOLSET_ROOT}/root/usr/bin/ranlib")

message(STATUS "Using devtoolset-10 (GCC 10) from ${PLOUTUS_TOOLSET_ROOT}")
