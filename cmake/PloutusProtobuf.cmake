include_guard(GLOBAL)

function(ploutus_protobuf_generate_cpp target proto_dir)
    set(_proto_files "")
    foreach(_proto ${ARGN})
        list(APPEND _proto_files "${proto_dir}/${_proto}")
    endforeach()

    set(_cpp_out "")
    set(_hdr_out "")
    foreach(_pf ${_proto_files})
        get_filename_component(_base ${_pf} NAME_WE)
        file(RELATIVE_PATH _rel "${proto_dir}" "${_pf}")
        get_filename_component(_rel_dir "${_rel}" DIRECTORY)
        if(_rel_dir)
            list(APPEND _cpp_out "${CMAKE_CURRENT_BINARY_DIR}/${_rel_dir}/${_base}.pb.cc")
            list(APPEND _hdr_out "${CMAKE_CURRENT_BINARY_DIR}/${_rel_dir}/${_base}.pb.h")
        else()
            list(APPEND _cpp_out "${CMAKE_CURRENT_BINARY_DIR}/${_base}.pb.cc")
            list(APPEND _hdr_out "${CMAKE_CURRENT_BINARY_DIR}/${_base}.pb.h")
        endif()
    endforeach()

    if(TARGET protoc)
        set(_protoc "$<TARGET_FILE:protoc>")
        set(_protoc_dep protoc)
    else()
        set(_protoc "${Protobuf_PROTOC_EXECUTABLE}")
        set(_protoc_dep "${Protobuf_PROTOC_EXECUTABLE}")
    endif()

    set(_gen_srcs "")
    set(_gen_hdrs "")
    foreach(_pf ${_proto_files})
        get_filename_component(_base ${_pf} NAME_WE)
        file(RELATIVE_PATH _rel "${proto_dir}" "${_pf}")
        get_filename_component(_rel_dir "${_rel}" DIRECTORY)
        if(_rel_dir)
            set(_cc "${CMAKE_CURRENT_BINARY_DIR}/${_rel_dir}/${_base}.pb.cc")
            set(_hh "${CMAKE_CURRENT_BINARY_DIR}/${_rel_dir}/${_base}.pb.h")
            set(_mkdir_cmd COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/${_rel_dir}")
        else()
            set(_cc "${CMAKE_CURRENT_BINARY_DIR}/${_base}.pb.cc")
            set(_hh "${CMAKE_CURRENT_BINARY_DIR}/${_base}.pb.h")
            set(_mkdir_cmd)
        endif()
        add_custom_command(
            OUTPUT "${_cc}" "${_hh}"
            ${_mkdir_cmd}
            COMMAND ${_protoc}
                --cpp_out=${CMAKE_CURRENT_BINARY_DIR}
                -I${proto_dir}
                ${_pf}
            DEPENDS ${_pf} ${_protoc_dep}
            COMMENT "Generating C++ from ${_pf}"
            VERBATIM
        )
        list(APPEND _gen_srcs "${_cc}")
        list(APPEND _gen_hdrs "${_hh}")
    endforeach()

    target_sources(${target} PRIVATE ${_gen_srcs})
    target_include_directories(${target} PUBLIC ${CMAKE_CURRENT_BINARY_DIR})
    set_source_files_properties(${_gen_srcs} ${_gen_hdrs} PROPERTIES GENERATED TRUE)
endfunction()

function(ploutus_protobuf_generate_python out_var proto_dir python_out_dir)
    # .proto files use "package ploutus.protobuf;" -> protoc writes under ploutus/protobuf/
    set(_py_pkg_dir "${python_out_dir}/ploutus/protobuf")
    set(_outputs "")
    foreach(_proto ${ARGN})
        get_filename_component(_base ${_proto} NAME_WE)
        list(APPEND _outputs "${_py_pkg_dir}/${_base}_pb2.py")
    endforeach()

    if(TARGET protoc)
        set(_protoc "$<TARGET_FILE:protoc>")
        set(_protoc_dep protoc)
    else()
        set(_protoc "${Protobuf_PROTOC_EXECUTABLE}")
        set(_protoc_dep "${Protobuf_PROTOC_EXECUTABLE}")
    endif()

    set(_commands "")
    foreach(_proto ${ARGN})
        list(APPEND _commands
            COMMAND ${_protoc}
                --python_out=${python_out_dir}
                -I${proto_dir}
                ${proto_dir}/${_proto}
        )
    endforeach()

    set(_proto_deps "")
    foreach(_proto ${ARGN})
        list(APPEND _proto_deps "${proto_dir}/${_proto}")
    endforeach()

    add_custom_command(
        OUTPUT ${_outputs}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${_py_pkg_dir}
        ${_commands}
        DEPENDS ${_proto_deps} ${_protoc_dep}
        COMMENT "Generating Python protobuf for ploutus"
        VERBATIM
    )
    set(${out_var} ${_outputs} PARENT_SCOPE)
endfunction()
