include_guard(GLOBAL)

# Register vendor .so files and build a static adapter library.
# Usage:
#   ploutus_adapter_module(NAME ctp SRCS ... INCS ... VENDOR_LIBS path1 path2)

function(ploutus_adapter_module)
    set(options "")
    set(oneValueArgs NAME)
    set(multiValueArgs SRCS INCS VENDOR_LIBS)
    cmake_parse_arguments(ARG "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    set(_vendor_libs ${ARG_VENDOR_LIBS} ${ARG_UNPARSED_ARGUMENTS})
    set(_sdk_ok TRUE)
    foreach(_lib IN LISTS _vendor_libs)
        if(NOT EXISTS "${_lib}")
            set(_sdk_ok FALSE)
        endif()
    endforeach()
    if(NOT _sdk_ok)
        message(STATUS
            "Skipping ${ARG_NAME} adapter: vendor SDK missing under "
            "${CMAKE_CURRENT_SOURCE_DIR} (place SDK manually or disable the "
            "matching PLOUTUS_BUILD_* option)")
        return()
    endif()

    foreach(_lib IN LISTS _vendor_libs)
        ploutus_register_vendor_lib("${_lib}")
    endforeach()

    ploutus_add_adapter_static(
        NAME ${ARG_NAME}
        SRCS ${ARG_SRCS}
        INCS ${ARG_INCS}
    )
endfunction()
