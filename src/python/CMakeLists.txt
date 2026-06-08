set(_cmod_srcs
    db.cpp
    log.cpp
    mkt.cpp
    prc.cpp
    conf.cpp
    backtest.cpp
    simulator.cpp
    callback.cpp
    order_handler.cpp
)

add_library(c_mod SHARED ${_cmod_srcs})
set_target_properties(c_mod PROPERTIES OUTPUT_NAME c_mod PREFIX "lib")

ploutus_apply_common_compile_options(c_mod)

foreach(_pair
    "PLOUTUS_BUILD_ZMQ;zmq_svr"
    "PLOUTUS_BUILD_AMQP;amqp_svr"
    "PLOUTUS_BUILD_CTP;ctp"
    "PLOUTUS_BUILD_USTP;ustp"
    "PLOUTUS_BUILD_DFITC;dfitc"
    "PLOUTUS_BUILD_REM;rem"
    "PLOUTUS_BUILD_XTP;xtp"
    "PLOUTUS_BUILD_OES;oes"
    "PLOUTUS_BUILD_OESCAP;oescap"
    "PLOUTUS_BUILD_SIPUI;sipui"
    "PLOUTUS_BUILD_REMD;remd"
    "PLOUTUS_BUILD_GXMD;gxmd"
    "PLOUTUS_BUILD_GXL2P;gxl2p"
    "PLOUTUS_BUILD_USTPL2;ustpl2"
    "PLOUTUS_BUILD_DCEL2;dcel2"
)
    list(GET _pair 0 _def)
    list(GET _pair 1 _tgt)
    if(TARGET ${_tgt})
        target_compile_definitions(c_mod PRIVATE ${_def})
    endif()
endforeach()

target_include_directories(c_mod PRIVATE
    ${PLOUTUS_REPO_ROOT}/src/middleware
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PLOUTUS_PUBLIC_INCLUDE_DIR}
    ${PLOUTUS_CORE_DIR}
    ${PLOUTUS_ADAPTERS_DIR}
    ${CMAKE_BINARY_DIR}/ploutus_core
)

target_link_libraries(c_mod PRIVATE
    ${_ploutus_cmod_deps}
    protobuf::libprotobuf
)

if(ZMQ_FOUND)
    ploutus_link_zmq(c_mod PRIVATE)
endif()
if(RABBITMQ_FOUND)
    ploutus_link_rabbitmq(c_mod PRIVATE)
endif()
if(TARGET jsoncpp::jsoncpp)
    target_link_libraries(c_mod PRIVATE jsoncpp::jsoncpp)
endif()
if(UUID_LIBRARY)
    target_link_libraries(c_mod PRIVATE ${UUID_LIBRARY})
endif()
if(FFI_LIBRARY)
    target_link_libraries(c_mod PRIVATE ${FFI_LIBRARY})
endif()
if(DL_LIBRARY)
    target_link_libraries(c_mod PRIVATE ${DL_LIBRARY})
endif()

# Vendor .so: link-time search only; runtime loads from build/ploutus via $ORIGIN
function(_ploutus_link_vendor_so target libpath)
    ploutus_resolve_vendor_link_path("${libpath}" _resolved)
    if(_resolved)
        get_filename_component(_libdir "${_resolved}" DIRECTORY)
        target_link_options(${target} PRIVATE "-Wl,-rpath-link,${_libdir}")
        target_link_libraries(${target} PRIVATE "${_resolved}")
    endif()
endfunction()

if(PLOUTUS_BUILD_OES)
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/oes/v0.15.5.4-20180222/lib/liboes_api.so")
endif()
if(PLOUTUS_BUILD_SIPUI)
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/sipui/sipui_20190118/lib/libsipui2x64.so")
endif()
if(PLOUTUS_BUILD_REMD)
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/remd/v1.0/lib/libremd_api.so")
endif()
if(PLOUTUS_BUILD_GXMD)
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/gxmd/v0.1/lib/libgxmd_api.so")
endif()
if(PLOUTUS_BUILD_GXL2P)
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/gxl2p/v0.1/lib/libcffexl2_api.so")
endif()
if(PLOUTUS_BUILD_USTPL2)
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/ustpl2/v0.1/lib/libustpl2_api.so")
endif()
if(PLOUTUS_BUILD_DCEL2)
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/dcel2/v0.1/lib/libdcel2_api.so")
endif()
if(PLOUTUS_BUILD_OESCAP)
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/oescap/v0.1/lib/liboescap_api.so")
endif()
if(PLOUTUS_BUILD_REM)
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/rem/v2.0.3.51/lib/libEESTraderApi.so")
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/rem/v2.0.3.51/lib/libEESQuoteApi.so")
endif()
if(PLOUTUS_BUILD_XTP)
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/xtp/v1.1.12.7/lib/libxtpquoteapiD.so")
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/xtp/v1.1.12.7/lib/libxtptraderapiD.so")
endif()
if(PLOUTUS_BUILD_CTP)
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/thostmduserapi_se.so")
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/thosttraderapi_se.so")
endif()
if(PLOUTUS_BUILD_USTP)
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/ustp/v2.00-P01/lib/libUSTPmduserapi.so")
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/ustp/v2.00-P01/lib/libUSTPtraderapi.so")
endif()
if(PLOUTUS_BUILD_DFITC)
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/dfitc/v1.4.1.5/lib/libDFITCMdApi_EN.so")
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/dfitc/v1.4.1.5/lib/libDFITCTraderApi_EN.so")
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/dfitc/x1v1.5.0.11/lib/libx1_dfitc_api.so")
    _ploutus_link_vendor_so(c_mod "${PLOUTUS_ADAPTERS_DIR}/dfitc/l2v1.1.5.1/lib/liblevel2Api.so")
endif()

set_target_properties(c_mod PROPERTIES
    BUILD_WITH_INSTALL_RPATH TRUE
    INSTALL_RPATH "\$ORIGIN"
)
target_link_options(c_mod PRIVATE "-Wl,--disable-new-dtags")

add_dependencies(c_mod ploutus_py_protobuf)
