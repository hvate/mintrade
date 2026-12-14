cmake_minimum_required(VERSION 3.22)

# mintrade / ploutus — single configure entry (CentOS 7: scripts/bootstrap-centos7.sh)
project(ploutus VERSION 3.7.0 LANGUAGES CXX C)

set(PLOUTUS_REPO_ROOT "${CMAKE_SOURCE_DIR}" CACHE PATH "mintrade repository root")
file(MAKE_DIRECTORY "${PLOUTUS_REPO_ROOT}/include")
file(MAKE_DIRECTORY "${PLOUTUS_REPO_ROOT}/libs")

# Must be after project(): project() resets CMAKE_MODULE_PATH (CMake policy CMP0017).
list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug Release RelWithDebInfo)
endif()

# CentOS 7 devtoolset (optional toolchain file: cmake/toolchains/centos7-devtoolset.cmake)
if(DEFINED ENV{PLOUTUS_TOOLSET_ROOT})
    set(_ts "$ENV{PLOUTUS_TOOLSET_ROOT}")
    set(CMAKE_C_COMPILER "${_ts}/root/usr/bin/gcc" CACHE FILEPATH "C compiler" FORCE)
    set(CMAKE_CXX_COMPILER "${_ts}/root/usr/bin/g++" CACHE FILEPATH "CXX compiler" FORCE)
endif()

# Project-wide language cap: C++17 maximum (CentOS 7 / devtoolset-10).
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
message(STATUS "C++ standard: C++17 (project maximum)")
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(PloutusCommon)
ploutus_ensure_public_include_symlinks()
include(PloutusThirdparty)
include(PloutusRpm)

# --- Adapter build options (PLOUTUS_BUILD_*) ---
# 实盘只用 CTP：其余柜台 / 行情适配器默认不编，需要时 -DPLOUTUS_BUILD_<名字>=ON
option(PLOUTUS_BUILD_TESTS "Build unit tests (ut)" OFF)
option(PLOUTUS_BUILD_CPP_EXAMPLES "Build C++ demos under src/examples/cpp (live/ backtest/ adapters/ tools/)" OFF)
option(PLOUTUS_BUILD_ZMQ "Build ZeroMQ market-data server" ON)
option(PLOUTUS_BUILD_AMQP "Build RabbitMQ market-data server" ON)
option(PLOUTUS_BUILD_CTP "Build CTP adapter" ON)
option(PLOUTUS_BUILD_USTP "Build USTP adapter" OFF)
option(PLOUTUS_BUILD_REM "Build REM adapter" OFF)
option(PLOUTUS_BUILD_XTP "Build XTP adapter" OFF)
option(PLOUTUS_BUILD_OES "Build OES adapter" OFF)
option(PLOUTUS_BUILD_OESCAP "Build OES CAP adapter" OFF)
option(PLOUTUS_BUILD_SIPUI "Build SIPUI adapter" OFF)
option(PLOUTUS_BUILD_REMD "Build REMD adapter" OFF)
option(PLOUTUS_BUILD_GXMD "Build GXMD adapter" OFF)
option(PLOUTUS_BUILD_GXL2P "Build CFFEX L2 adapter" OFF)
option(PLOUTUS_BUILD_USTPL2 "Build USTP L2 adapter" OFF)
option(PLOUTUS_BUILD_DCEL2 "Build DCE L2 adapter" OFF)
option(PLOUTUS_BUILD_PYTHON "Build Python extension libc_mod.so" ON)
option(PLOUTUS_COPY_PYTHON_SCRIPTS "Copy src/python/scripts into runtime tree" ON)
option(PLOUTUS_BUILD_RPM "Build Python bdist_rpm after compile" OFF)

# --- Dependencies ---
set(THREADS_PREFER_PTHREAD_FLAG ON)
# EL7 devtoolset: FindThreads try_compile can fail to inherit CXX in sub-builds.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(CMAKE_THREAD_LIBS_INIT "-lpthread")
endif()
find_package(Threads REQUIRED)

ploutus_add_bundled_spdlog()
ploutus_add_bundled_simdjson()

if(PLOUTUS_USE_THIRDPARTY AND NOT PLOUTUS_USE_SYSTEM_LIBS)
    if(NOT EXISTS "${PLOUTUS_THIRDPARTY_DIR}/CMakeLists.txt")
        message(FATAL_ERROR
            "${PLOUTUS_THIRDPARTY_DIR}/CMakeLists.txt missing. "
            "Run: bash thirdparty/fetch-vendor.sh")
    endif()
    add_subdirectory(${PLOUTUS_THIRDPARTY_DIR} thirdparty)
endif()
ploutus_resolve_thirdparty_deps()

if(NOT TARGET protobuf::libprotobuf)
    message(FATAL_ERROR
        "protobuf::libprotobuf not found. "
        "Install protobuf-devel (default) or run thirdparty/fetch-vendor.sh "
        "with -DPLOUTUS_USE_THIRDPARTY=ON -DPLOUTUS_USE_SYSTEM_LIBS=OFF")
endif()

find_library(UUID_LIBRARY NAMES uuid)
find_library(FFI_LIBRARY NAMES ffi)
find_library(DL_LIBRARY NAMES dl)

include(PloutusProtobuf)

add_subdirectory(src/core ploutus_core)

if(PLOUTUS_BUILD_ZMQ)
    if(ZMQ_FOUND)
        add_subdirectory(src/middleware/zmq middleware/zmq)
    else()
        message(WARNING "ZeroMQ not found — disabling PLOUTUS_BUILD_ZMQ")
    endif()
endif()

if(PLOUTUS_BUILD_AMQP)
    if(RABBITMQ_FOUND)
        add_subdirectory(src/middleware/amqp middleware/amqp)
    else()
        message(WARNING "librabbitmq not found — disabling PLOUTUS_BUILD_AMQP")
    endif()
endif()

if(PLOUTUS_BUILD_CTP)
    add_subdirectory(${PLOUTUS_ADAPTERS_DIR}/ctp ctp)
endif()
if(PLOUTUS_BUILD_USTP)
    add_subdirectory(${PLOUTUS_ADAPTERS_DIR}/ustp ustp)
endif()
if(PLOUTUS_BUILD_REM)
    add_subdirectory(${PLOUTUS_ADAPTERS_DIR}/rem rem)
endif()
if(PLOUTUS_BUILD_XTP)
    add_subdirectory(${PLOUTUS_ADAPTERS_DIR}/xtp xtp)
endif()
if(PLOUTUS_BUILD_OES)
    add_subdirectory(${PLOUTUS_ADAPTERS_DIR}/oes oes)
endif()
if(PLOUTUS_BUILD_OESCAP)
    add_subdirectory(${PLOUTUS_ADAPTERS_DIR}/oescap oescap)
endif()
if(PLOUTUS_BUILD_SIPUI)
    add_subdirectory(${PLOUTUS_ADAPTERS_DIR}/sipui sipui)
endif()
if(PLOUTUS_BUILD_REMD)
    add_subdirectory(${PLOUTUS_ADAPTERS_DIR}/remd remd)
endif()
if(PLOUTUS_BUILD_GXMD)
    add_subdirectory(${PLOUTUS_ADAPTERS_DIR}/gxmd gxmd)
endif()
if(PLOUTUS_BUILD_GXL2P)
    add_subdirectory(${PLOUTUS_ADAPTERS_DIR}/gxl2p gxl2p)
endif()
if(PLOUTUS_BUILD_USTPL2)
    add_subdirectory(${PLOUTUS_ADAPTERS_DIR}/ustpl2 ustpl2)
endif()
if(PLOUTUS_BUILD_DCEL2)
    add_subdirectory(${PLOUTUS_ADAPTERS_DIR}/dcel2 dcel2)
endif()

# Python 扩展实盘、回测都要：三个库全链
set(_ploutus_cmod_deps ploutus_core ploutus_live ploutus_backtest)
foreach(_t IN ITEMS zmq_svr amqp_svr ctp ustp rem xtp oes oescap sipui remd gxmd gxl2p ustpl2 dcel2)
    if(TARGET ${_t})
        list(APPEND _ploutus_cmod_deps ${_t})
    endif()
endforeach()

if(PLOUTUS_BUILD_PYTHON)
    add_subdirectory(${PLOUTUS_PYTHON_DIR} python)
endif()

ploutus_add_vendor_copy_target()

if(PLOUTUS_COPY_PYTHON_SCRIPTS)
    add_custom_target(ploutus_py_scripts
        COMMAND ${CMAKE_COMMAND} -E make_directory "${PLOUTUS_RUNTIME_DIR}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${PLOUTUS_PYTHON_DIR}/scripts"
            "${PLOUTUS_RUNTIME_DIR}"
        COMMENT "Copying Python scripts to ${PLOUTUS_RUNTIME_DIR}"
    )
endif()

find_package(Git QUIET)
set(_git_hash "1")
if(GIT_FOUND AND EXISTS "${PLOUTUS_REPO_ROOT}/.git")
    execute_process(
        COMMAND ${GIT_EXECUTABLE} rev-parse --short=7 HEAD
        WORKING_DIRECTORY ${PLOUTUS_REPO_ROOT}
        OUTPUT_VARIABLE _git_hash
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
endif()
set(_ver_py "${PLOUTUS_RUNTIME_DIR}/ver.py")
add_custom_command(
    OUTPUT "${_ver_py}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${PLOUTUS_RUNTIME_DIR}"
    COMMAND ${CMAKE_COMMAND} -DVER_PY="${_ver_py}" -DVER_STR="${PROJECT_VERSION}.${_git_hash}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/WriteVerPy.cmake"
    COMMENT "Generating ver.py"
)
add_custom_target(ploutus_ver_py DEPENDS "${_ver_py}")

configure_file(
    "${PLOUTUS_PYTHON_DIR}/setup.py"
    "${CMAKE_BINARY_DIR}/setup.py"
    COPYONLY
)

add_custom_target(ploutus ALL
    COMMENT "Ploutus runtime bundle in ${PLOUTUS_RUNTIME_DIR}"
)

if(TARGET c_mod)
    add_dependencies(ploutus c_mod)
endif()
if(TARGET ploutus_vendor_libs)
    add_dependencies(ploutus ploutus_vendor_libs)
endif()
if(TARGET ploutus_py_scripts)
    add_dependencies(ploutus ploutus_py_scripts)
endif()
add_dependencies(ploutus ploutus_ver_py ploutus_py_protobuf)

ploutus_add_rpm_target()

if(PLOUTUS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(${PLOUTUS_TESTS_DIR} tests)
endif()

if(PLOUTUS_BUILD_CPP_EXAMPLES)
    add_subdirectory(${PLOUTUS_REPO_ROOT}/src/examples/cpp examples/cpp)
    if(TARGET cpp_demos)
        add_dependencies(ploutus cpp_demos)
    endif()
endif()

message(STATUS "Ploutus runtime directory: ${PLOUTUS_RUNTIME_DIR}")
message(STATUS "Ploutus C++ demo directory: ${PLOUTUS_BIN_DIR}")
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")

