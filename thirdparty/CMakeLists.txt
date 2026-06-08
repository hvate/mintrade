
# Keep vendored artifacts under ${CMAKE_BINARY_DIR}/{bin,lib}, separate from build/ploutus/ runtime.
set(PLOUTUS_THIRDPARTY_UNIFIED_OUTPUT 1)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin" CACHE PATH "" FORCE)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib" CACHE PATH "" FORCE)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib" CACHE PATH "" FORCE)

# Vendored dependencies under thirdparty/<name>/
# Built from source when present: jsoncpp, zeromq, protobuf, rabbitmq-c, spdlog.
# Run thirdparty/fetch-vendor.sh to download sources (symlinks or versioned dirs).

if(PLOUTUS_USE_THIRDPARTY AND NOT PLOUTUS_USE_SYSTEM_LIBS)
    # spdlog 1.15.0 is always built via ploutus_add_bundled_spdlog() in root CMakeLists.txt
    # Static jsoncpp/protobuf must be PIC when linked into libc_mod.so (Python extension).
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)

    # --- jsoncpp (static) ---
    set(JSONCPP_WITH_TESTS OFF CACHE BOOL "Disable jsoncpp tests when built as ploutus subdir" FORCE)
    set(JSONCPP_WITH_POST_BUILD_UNITTEST OFF CACHE BOOL "" FORCE)
    set(JSONCPP_WITH_PKGCONFIG_SUPPORT OFF CACHE BOOL "" FORCE)
    set(JSONCPP_WITH_CMAKE_PACKAGE OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "Static jsoncpp for ploutus" FORCE)
    set(BUILD_STATIC_LIBS ON CACHE BOOL "" FORCE)
    set(PLOUTUS_VENDORED_JSONCPP ON CACHE INTERNAL "")
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/jsoncpp/CMakeLists.txt")
        add_subdirectory(jsoncpp)
    set(PLOUTUS_VENDORED_JSONCPP ON CACHE INTERNAL "")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/jsoncpp-1.9.5/CMakeLists.txt")
        add_subdirectory(jsoncpp-1.9.5)
    endif()

    # --- zeromq ---
    set(_ploutus_saved_cxx "${CMAKE_CXX_COMPILER}")
    set(_ploutus_saved_c "${CMAKE_C_COMPILER}")
    set(ZMQ_BUILD_TESTS OFF CACHE BOOL "Disable zeromq tests in ploutus build" FORCE)
    set(ZMQ_BUILD_PERF OFF CACHE BOOL "" FORCE)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/zeromq/CMakeLists.txt")
        add_subdirectory(zeromq)
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/zeromq-4.1.6/CMakeLists.txt")
        add_subdirectory(zeromq-4.1.6)
    endif()
    if(_ploutus_saved_cxx)
        set(CMAKE_CXX_COMPILER "${_ploutus_saved_cxx}" CACHE FILEPATH "CXX compiler" FORCE)
    endif()
    if(_ploutus_saved_c)
        set(CMAKE_C_COMPILER "${_ploutus_saved_c}" CACHE FILEPATH "C compiler" FORCE)
    endif()

    # --- protobuf 2.6.1 (optional vendored; default: system via PLOUTUS_USE_SYSTEM_PROTOBUF) ---
    if(NOT PLOUTUS_USE_SYSTEM_PROTOBUF)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/protobuf/CMakeLists.txt")
            add_subdirectory(protobuf)
        elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/protobuf-2.6.1/CMakeLists.txt")
            add_subdirectory(protobuf-2.6.1)
        endif()
    endif()

    # --- rabbitmq-c 0.14.0 (requires CMake >= 3.22) ---
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/rabbitmq-c/CMakeLists.txt"
       OR EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/rabbitmq-c-0.14.0/CMakeLists.txt")
        if(CMAKE_VERSION VERSION_LESS "3.22")
            message(WARNING
                "rabbitmq-c 0.14.0 requires CMake >= 3.22 (found ${CMAKE_VERSION}); "
                "skipping vendored rabbitmq-c build")
        else()
            set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
            set(BUILD_TOOLS OFF CACHE BOOL "" FORCE)
            set(BUILD_API_DOCS OFF CACHE BOOL "" FORCE)
            set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
            set(ENABLE_SSL_SUPPORT OFF CACHE BOOL "Disable OpenSSL for vendored rabbitmq-c" FORCE)
            set(BUILD_STATIC_LIBS OFF CACHE BOOL "" FORCE)
            set(BUILD_SHARED_LIBS ON CACHE BOOL "" FORCE)
            set(INSTALL_STATIC_LIBS OFF CACHE BOOL "" FORCE)
            if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/rabbitmq-c/CMakeLists.txt")
                add_subdirectory(rabbitmq-c)
            else()
                add_subdirectory(rabbitmq-c-0.14.0)
            endif()
        endif()
    endif()
endif()
