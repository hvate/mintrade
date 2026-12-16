# CentOS 7 + devtoolset-7 (GCC 7). Project requires C++17; prefer centos7-devtoolset-10.cmake
set(PLOUTUS_TOOLSET_ROOT "/opt/rh/devtoolset-7" CACHE PATH "Red Hat devtoolset root")

set(CMAKE_C_COMPILER "${PLOUTUS_TOOLSET_ROOT}/root/usr/bin/gcc")
set(CMAKE_CXX_COMPILER "${PLOUTUS_TOOLSET_ROOT}/root/usr/bin/g++")

set(CMAKE_AR "${PLOUTUS_TOOLSET_ROOT}/root/usr/bin/ar")
set(CMAKE_RANLIB "${PLOUTUS_TOOLSET_ROOT}/root/usr/bin/ranlib")

message(STATUS "Using devtoolset-7 compilers from ${PLOUTUS_TOOLSET_ROOT}")

# Skip compiler sanity checks; subproject try_compile on EL7 can lose toolchain state.
