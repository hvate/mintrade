# Shared compile settings and helpers for ploutus (CentOS 7 / devtoolset-10, C++17)

include_guard(GLOBAL)

if(NOT DEFINED PLOUTUS_REPO_ROOT)
    get_filename_component(PLOUTUS_REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
endif()
if(NOT DEFINED PLOUTUS_CORE_DIR)
    set(PLOUTUS_CORE_DIR "${PLOUTUS_REPO_ROOT}/src/core")
endif()
if(NOT DEFINED PLOUTUS_ADAPTERS_DIR)
    set(PLOUTUS_ADAPTERS_DIR "${PLOUTUS_REPO_ROOT}/src/adapters")
endif()
if(NOT DEFINED PLOUTUS_PYTHON_DIR)
    set(PLOUTUS_PYTHON_DIR "${PLOUTUS_REPO_ROOT}/src/python")
endif()
if(NOT DEFINED PLOUTUS_TESTS_DIR)
    set(PLOUTUS_TESTS_DIR "${PLOUTUS_REPO_ROOT}/tests")
endif()
if(NOT DEFINED PLOUTUS_THIRDPARTY_DIR)
    set(PLOUTUS_THIRDPARTY_DIR "${PLOUTUS_REPO_ROOT}/thirdparty")
endif()

# Legacy alias: repo root (adapters use ${PLOUTUS_REPO_ROOT}/cmake/PloutusAdapter.cmake)
set(PLOUTUS_PROJECT_DIR "${PLOUTUS_REPO_ROOT}")

set(PLOUTUS_RUNTIME_DIR "${CMAKE_BINARY_DIR}/ploutus" CACHE PATH
    "Runtime output: libc_mod.so, vendor .so, Python package tree")
set(PLOUTUS_BIN_DIR "${CMAKE_BINARY_DIR}/bin" CACHE PATH
    "Executable output: C++ demo_* binaries")

# devtoolset libstdc++ (vendor prebuilt .so need GLIBCXX_3.4.21+ at link time on EL7)
if(NOT DEFINED PLOUTUS_TOOLSET_ROOT)
    if(DEFINED ENV{PLOUTUS_TOOLSET_ROOT})
        set(PLOUTUS_TOOLSET_ROOT "$ENV{PLOUTUS_TOOLSET_ROOT}")
    elseif(EXISTS "/opt/rh/devtoolset-10/root/usr/lib64/libstdc++.so.6")
        set(PLOUTUS_TOOLSET_ROOT "/opt/rh/devtoolset-10")
    elseif(EXISTS "/opt/rh/devtoolset-7/root/usr/lib64/libstdc++.so.6")
        set(PLOUTUS_TOOLSET_ROOT "/opt/rh/devtoolset-7")
    endif()
endif()
if(PLOUTUS_TOOLSET_ROOT AND EXISTS "${PLOUTUS_TOOLSET_ROOT}/root/usr/lib64")
    set(PLOUTUS_TOOLSET_LIBDIR "${PLOUTUS_TOOLSET_ROOT}/root/usr/lib64")
else()
    set(PLOUTUS_TOOLSET_LIBDIR "")
endif()

# Do not embed adapter source lib/ paths in libc_mod.so DT_RUNPATH (vendor .so copied to runtime dir)
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH FALSE)

set(PLOUTUS_LIBS_DIR "${PLOUTUS_REPO_ROOT}/libs" CACHE PATH
    "Static archives: libploutus.a, libctp.a, adapter .a")
set(PLOUTUS_PUBLIC_INCLUDE_DIR "${PLOUTUS_REPO_ROOT}/include" CACHE PATH
    "Public headers: include/ploutus/...")

file(MAKE_DIRECTORY "${PLOUTUS_LIBS_DIR}")
file(MAKE_DIRECTORY "${PLOUTUS_BIN_DIR}")

# include/ploutus/<module>/ -> src/core/<module>/ (stable #include <ploutus/...> prefix)
function(ploutus_ensure_public_include_symlinks)
    set(_modules
        time interface log exchange signal trade protobuf utils
        pricer conf types tools runtime backtest json monitor
    )
    set(_ploutus_inc "${PLOUTUS_PUBLIC_INCLUDE_DIR}/ploutus")
    file(MAKE_DIRECTORY "${_ploutus_inc}")
    foreach(_mod IN LISTS _modules)
        set(_src "${PLOUTUS_CORE_DIR}/${_mod}")
        set(_link "${_ploutus_inc}/${_mod}")
        if(NOT EXISTS "${_src}")
            message(WARNING "Public include: src/core/${_mod}/ missing — skip symlink")
            continue()
        endif()
        if(EXISTS "${_link}" AND NOT IS_SYMLINK "${_link}")
            # Windows 上检出（core.symlinks=false）时 git 的符号链接会变成内容为目标路径的小文本文件
            message(FATAL_ERROR "${_link} exists but is not a symlink to ${_src}. "
                "A checkout made on Windows turns git symlinks into small text files: restore them with "
                "'git config core.symlinks true' and re-checkout, see docs/TROUBLESHOOTING.md")
        endif()
        if(NOT EXISTS "${_link}")
            file(RELATIVE_PATH _rel "${_ploutus_inc}" "${_src}")
            file(CREATE_LINK "${_rel}" "${_link}" SYMBOLIC)
            message(STATUS "Created include/ploutus/${_mod} -> ${_rel}")
        endif()
    endforeach()
endfunction()

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${PLOUTUS_LIBS_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${PLOUTUS_RUNTIME_DIR}")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PLOUTUS_RUNTIME_DIR}")

function(ploutus_set_cpp_demo_output target)
    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${PLOUTUS_BIN_DIR}"
    )
endfunction()

function(ploutus_set_cpp_demo_vendor target)
    ploutus_set_cpp_demo_output(${target})
    set_target_properties(${target} PROPERTIES
        BUILD_WITH_INSTALL_RPATH TRUE
        INSTALL_RPATH "\$ORIGIN/../ploutus"
    )
    if(PLOUTUS_TOOLSET_LIBDIR)
        target_link_options(${target} PRIVATE
            "-Wl,-rpath-link,${PLOUTUS_TOOLSET_LIBDIR}")
    endif()
    target_link_libraries(${target} PRIVATE stdc++)
endfunction()

# Link a vendor .so into a demo/c_mod target (rpath-link vendor dir).
function(ploutus_link_vendor_so target so_path)
    ploutus_resolve_vendor_link_path("${so_path}" _resolved)
    if(NOT _resolved)
        return()
    endif()
    get_filename_component(_libdir "${_resolved}" DIRECTORY)
    target_link_options(${target} PRIVATE "-Wl,-rpath-link,${_libdir}")
    target_link_libraries(${target} PRIVATE "${_resolved}")
endfunction()

define_property(GLOBAL PROPERTY PLOUTUS_VENDOR_LIBS
    BRIEF_DOCS "Vendor shared libraries to copy into runtime dir"
    FULL_DOCS "List of absolute paths to vendor .so files")

function(ploutus_resolve_vendor_link_path so_path out_var)
    if(NOT EXISTS "${so_path}")
        set(${out_var} "" PARENT_SCOPE)
        return()
    endif()
    get_filename_component(_abs "${so_path}" ABSOLUTE)
    get_filename_component(_dir "${_abs}" DIRECTORY)
    get_filename_component(_name "${_abs}" NAME)
    if(_name MATCHES "^lib")
        set(${out_var} "${_abs}" PARENT_SCOPE)
        return()
    endif()
    set(_link "${_dir}/lib${_name}")
    # 仓库里的 lib*.so 是符号链接；Windows 上检出后变成只有几十字节的文本文件，链接器会把它当链接脚本报错，这里先拦下
    if(EXISTS "${_link}" AND NOT IS_SYMLINK "${_link}" AND NOT IS_DIRECTORY "${_link}")
        file(SIZE "${_link}" _link_size)
        if(_link_size LESS 256)
            message(FATAL_ERROR "${_link} is a ${_link_size}-byte file, not a symlink to ${_name}. "
                "A checkout made on Windows turns git symlinks into small text files: restore them with "
                "'git config core.symlinks true' and re-checkout, see docs/TROUBLESHOOTING.md")
        endif()
    endif()
    # 悬空链接（例如指向别的机器上的绝对路径）EXISTS 为假，先删掉再建
    if(IS_SYMLINK "${_link}" AND NOT EXISTS "${_link}")
        file(REMOVE "${_link}")
    endif()
    if(NOT EXISTS "${_link}")
        # 相对链接：仓库换目录/换机器仍然有效
        execute_process(
            COMMAND ${CMAKE_COMMAND} -E create_symlink "${_name}" "${_link}"
            RESULT_VARIABLE _symlink_rc
        )
        if(NOT _symlink_rc EQUAL 0)
            message(FATAL_ERROR "Failed to create vendor link symlink: ${_link} -> ${_abs}")
        endif()
        message(STATUS "CTP/vendor link: ${_link} -> ${_name}")
    endif()
    set(${out_var} "${_link}" PARENT_SCOPE)
endfunction()

function(ploutus_register_vendor_lib src)
    if(NOT EXISTS "${src}")
        message(WARNING "Vendor library not found (skipped): ${src}")
        return()
    endif()
    get_property(_libs GLOBAL PROPERTY PLOUTUS_VENDOR_LIBS)
    if(NOT _libs)
        set(_libs "")
    endif()
    list(APPEND _libs "${src}")
    set_property(GLOBAL PROPERTY PLOUTUS_VENDOR_LIBS "${_libs}")
endfunction()

function(ploutus_apply_common_compile_options target)
    target_compile_features(${target} PUBLIC cxx_std_17)
    target_compile_options(${target} PRIVATE
        -pthread
        -pedantic
        -Wall
        -Wextra
        # 交易所 SPI 回调大量重写只用到部分参数，逐个标注收益低
        -Wno-unused-parameter
        -Wno-unused-local-typedefs
        -Wno-long-long
        # GCC 对 protobuf/spdlog 内联代码误报 stringop-overflow
        -Wno-stringop-overflow
        -fPIC
    )
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        target_compile_options(${target} PRIVATE -g)
        target_link_options(${target} PRIVATE --coverage)
    else()
        target_compile_options(${target} PRIVATE -O3)
    endif()
    # spdlog 1.15 bundled fmt can ICE on GCC 7.3 at -O3
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS "8.0")
        target_compile_definitions(${target} PRIVATE FMT_USE_CONSTEVAL=0 FMT_USE_CONSTEXPR=0)
        target_compile_options(${target} PRIVATE -O1)
    endif()
endfunction()

function(ploutus_add_adapter_static)
    set(options "")
    set(oneValueArgs NAME)
    set(multiValueArgs SRCS INCS)
    cmake_parse_arguments(ARG "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    add_library(${ARG_NAME} STATIC ${ARG_SRCS})
    ploutus_apply_common_compile_options(${ARG_NAME})
    # INCS 是厂商 SDK 头文件目录：按 SYSTEM 引入，不对第三方头文件报告警。
    if(ARG_INCS)
        target_include_directories(${ARG_NAME} SYSTEM PUBLIC ${ARG_INCS})
    endif()
    target_include_directories(${ARG_NAME} PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${PLOUTUS_CORE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
    )
    # 适配器和行情中间件都属实盘侧：链 ploutus_live（它再带上 ploutus_core）
    target_link_libraries(${ARG_NAME} PUBLIC ploutus_live)
endfunction()

function(ploutus_add_vendor_copy_target)
    get_property(_libs GLOBAL PROPERTY PLOUTUS_VENDOR_LIBS)
    if(NOT _libs)
        return()
    endif()
    set(_stamp "${CMAKE_BINARY_DIR}/ploutus_vendor_libs.stamp")
    set(_cmds "")
    foreach(_lib IN LISTS _libs)
        get_filename_component(_name "${_lib}" NAME)
        list(APPEND _cmds
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_lib}" "${PLOUTUS_RUNTIME_DIR}/"
        )
        # CTP thost*.so / LinuxDataCollect.so ship without lib prefix; linkers
        # record NEEDED as lib*.so — create runtime symlinks beside the copy.
        if(_name MATCHES "\\.so$" AND NOT _name MATCHES "^lib")
            list(APPEND _cmds
                COMMAND ${CMAKE_COMMAND} -E rm -f "${PLOUTUS_RUNTIME_DIR}/lib${_name}"
                COMMAND ${CMAKE_COMMAND} -E create_symlink "${_name}" "${PLOUTUS_RUNTIME_DIR}/lib${_name}"
            )
        endif()
    endforeach()
    add_custom_command(
        OUTPUT "${_stamp}"
        ${_cmds}
        COMMENT "Copying vendor libraries to ${PLOUTUS_RUNTIME_DIR}"
        VERBATIM
    )
    add_custom_target(ploutus_vendor_libs DEPENDS "${_stamp}")
endfunction()

# Boost.Filesystem (conf_t; CentOS 7: boost-devel)
function(ploutus_link_boost_filesystem target visibility)
    if(TARGET Boost::filesystem AND TARGET Boost::system)
        target_link_libraries(${target} ${visibility} Boost::filesystem Boost::system)
    else()
        find_package(Boost 1.53 QUIET COMPONENTS filesystem system endian)
        if(Boost_FOUND)
            target_include_directories(${target} ${visibility} ${Boost_INCLUDE_DIRS})
            target_link_libraries(${target} ${visibility} ${Boost_LIBRARIES})
        else()
            find_library(_ploutus_boost_fs NAMES boost_filesystem boost_filesystem-mt)
            find_library(_ploutus_boost_sys NAMES boost_system boost_system-mt)
            if(_ploutus_boost_fs AND _ploutus_boost_sys)
                target_link_libraries(${target} ${visibility} ${_ploutus_boost_fs} ${_ploutus_boost_sys})
            else()
                message(WARNING "boost_filesystem/boost_system not found — install boost-devel")
            endif()
        endif()
    endif()
    # EL7 boost-devel (1.53) has no Boost.Endian; vendored header-only copy in thirdparty/
    set(_ploutus_endian_vend "${PLOUTUS_THIRDPARTY_DIR}/boost-endian/include/boost/endian/conversion.hpp")
    if(EXISTS "${_ploutus_endian_vend}")
        set(_ploutus_have_system_endian FALSE)
        foreach(_inc IN ITEMS /usr/include /usr/local/include)
            if(EXISTS "${_inc}/boost/endian/conversion.hpp")
                set(_ploutus_have_system_endian TRUE)
                break()
            endif()
        endforeach()
        if(NOT _ploutus_have_system_endian)
            target_include_directories(${target} ${visibility} "${PLOUTUS_THIRDPARTY_DIR}/boost-endian/include")
        endif()
    endif()
endfunction()

# Catch2 v1.x single-header (tests only; see thirdparty/fetch-vendor.sh --catch-only)
function(ploutus_find_catch_v1_dir out_var)
    set(_dir "${PLOUTUS_THIRDPARTY_DIR}/catch-1.12.2")
    if(EXISTS "${_dir}/catch.hpp")
        set(${out_var} "${_dir}" PARENT_SCOPE)
    else()
        set(${out_var} "" PARENT_SCOPE)
    endif()
endfunction()
