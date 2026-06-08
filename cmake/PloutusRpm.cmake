# Optional Python bdist_rpm packaging (PLOUTUS_BUILD_RPM=ON)

include_guard(GLOBAL)

function(ploutus_add_rpm_target)
    if(NOT PLOUTUS_BUILD_RPM)
        return()
    endif()

    find_program(_ploutus_python2 NAMES python2 python)
    if(NOT _ploutus_python2)
        message(WARNING "python2 not found — PLOUTUS_BUILD_RPM disabled")
        return()
    endif()

    set(_rpm_stage "${CMAKE_BINARY_DIR}/rpm-stage")
    set(_rpm_dist "${CMAKE_BINARY_DIR}/dist")

    add_custom_target(ploutus_rpm
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${_rpm_stage}" "${_rpm_dist}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_rpm_stage}/ploutus"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${PLOUTUS_RUNTIME_DIR}" "${_rpm_stage}/ploutus"
        COMMAND ${CMAKE_COMMAND} -E copy
            "${CMAKE_BINARY_DIR}/setup.py" "${_rpm_stage}/setup.py"
        COMMAND ${_ploutus_python2} setup.py bdist_rpm --dist-dir "${_rpm_dist}"
        WORKING_DIRECTORY "${_rpm_stage}"
        COMMENT "Building Python RPM (bdist_rpm) into ${_rpm_dist}"
        VERBATIM
    )

    add_dependencies(ploutus_rpm ploutus)
    if(TARGET c_mod)
        add_dependencies(ploutus_rpm c_mod)
    endif()
endfunction()
