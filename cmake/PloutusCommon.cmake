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
        pricer bridge conf types console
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
            message(FATAL_ERROR "${_link} exists but is not a symlink to ${_src}")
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

# Link a vendor .so into a demo/c_mod target (rpath-link vendor dir + dfitc/x1 extras).
function(ploutus_link_vendor_so target so_path)
    ploutus_resolve_vendor_link_path("${so_path}" _resolved)
    if(NOT _resolved)
        return()
    endif()
    get_filename_component(_libdir "${_resolved}" DIRECTORY)
    get_filename_component(_name "${_resolved}" NAME)
    target_link_options(${target} PRIVATE "-Wl,-rpath-link,${_libdir}")
    target_link_libraries(${target} PRIVATE "${_resolved}")
    if(_name MATCHES "x1_dfitc|DFITC|dfitc|level2Api")
        if(DL_LIBRARY)
            target_link_libraries(${target} PRIVATE ${DL_LIBRARY})
        else()
            target_link_libraries(${target} PRIVATE dl)
        endif()
    endif()
    if(_name MATCHES "x1_dfitc")
        if(UUID_LIBRARY)
            target_link_libraries(${target} PRIVATE ${UUID_LIBRARY})
        else()
            target_link_libraries(${target} PRIVATE uuid)
        endif()
    endif()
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
    if(NOT EXISTS "${_link}")
        execute_process(
            COMMAND ${CMAKE_COMMAND} -E create_symlink "${_abs}" "${_link}"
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
        -Wno-unused-local-typedefs
        -Wno-long-long
        -Wno-unused-variable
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
    target_include_directories(${ARG_NAME} PUBLIC
        ${ARG_INCS}
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${PLOUTUS_CORE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
    )
    target_link_libraries(${ARG_NAME} PUBLIC ploutus_core)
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
