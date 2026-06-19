# C++ backtest / replay demos — one executable per .cpp in this directory.
# Copyright 2026 Hvate

set(_ploutus_cpp_demos
    demo_historical_tick_replay
    demo_market_update_backtest
    demo_live_trading_system
    demo_tick_replay_dump
    demo_dump_market_update
    demo_signal_factor_print
    demo_signal_local_sub
    demo_signal_single_factor
    demo_bar_factor
    demo_list_signals_conf
    demo_print_market_update_factors
    demo_query_dumper_commission
    demo_query_dumper_position
    demo_bridge_marketdata
    demo_bridge_regression_feed
    demo_generate_replay_sample
    demo_cond_trader
    demo_model_dumper
    demo_verify_replay_sample
    demo_pricerx_callback
    demo_td_console_orders
    demo_regression_construct
    demo_pricer_order_handler
    demo_strategy_dry_run
)

foreach(_demo IN LISTS _ploutus_cpp_demos)
    add_executable(${_demo} ${_demo}.cpp)
    ploutus_apply_common_compile_options(${_demo})
    target_include_directories(${_demo} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
    )
    target_link_libraries(${_demo} PRIVATE ploutus_core protobuf::libprotobuf)
    ploutus_link_boost_filesystem(${_demo} PRIVATE)
endforeach()

add_custom_target(cpp_demos DEPENDS ${_ploutus_cpp_demos})

# Live CTP demo (connect / strategy / full) — requires vendor SDK (src/adapters/ctp/v6.3.15/lib/)
if(TARGET ctp)
    add_executable(demo_ctp_live demo_ctp_live.cpp)
    ploutus_apply_common_compile_options(demo_ctp_live)
    target_include_directories(demo_ctp_live PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
        ${PLOUTUS_ADAPTERS_DIR}/ctp
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/include
    )
    target_link_libraries(demo_ctp_live PRIVATE ctp protobuf::libprotobuf)
    ploutus_link_boost_filesystem(demo_ctp_live PRIVATE)
    foreach(_ctp_so
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/thostmduserapi_se.so
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/thosttraderapi_se.so
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/LinuxDataCollect.so)
        ploutus_resolve_vendor_link_path("${_ctp_so}" _ctp_link)
        if(_ctp_link)
            get_filename_component(_ctp_libdir "${_ctp_link}" DIRECTORY)
            target_link_options(demo_ctp_live PRIVATE "-Wl,-rpath-link,${_ctp_libdir}")
            target_link_libraries(demo_ctp_live PRIVATE "${_ctp_link}")
        endif()
    endforeach()
    set_target_properties(demo_ctp_live PROPERTIES
        BUILD_WITH_INSTALL_RPATH TRUE
        INSTALL_RPATH "\$ORIGIN"
    )
    if(TARGET ploutus_vendor_libs)
        add_dependencies(demo_ctp_live ploutus_vendor_libs)
    endif()
    add_dependencies(cpp_demos demo_ctp_live)
endif()

# Live XTP MD dump — requires vendor SDK (src/adapters/xtp/v1.1.12.7/lib/)
if(TARGET xtp)
    add_executable(demo_xtp_md_dump demo_xtp_md_dump.cpp)
    ploutus_apply_common_compile_options(demo_xtp_md_dump)
    target_include_directories(demo_xtp_md_dump PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
        ${PLOUTUS_ADAPTERS_DIR}/xtp
        ${PLOUTUS_ADAPTERS_DIR}/xtp/v1.1.12.7/include
    )
    target_link_libraries(demo_xtp_md_dump PRIVATE xtp protobuf::libprotobuf)
    ploutus_link_boost_filesystem(demo_xtp_md_dump PRIVATE)
    foreach(_xtp_so
        ${PLOUTUS_ADAPTERS_DIR}/xtp/v1.1.12.7/lib/libxtpquoteapiD.so
        ${PLOUTUS_ADAPTERS_DIR}/xtp/v1.1.12.7/lib/libxtptraderapiD.so)
        ploutus_resolve_vendor_link_path("${_xtp_so}" _xtp_link)
        if(_xtp_link)
            get_filename_component(_xtp_libdir "${_xtp_link}" DIRECTORY)
            target_link_options(demo_xtp_md_dump PRIVATE "-Wl,-rpath-link,${_xtp_libdir}")
            target_link_libraries(demo_xtp_md_dump PRIVATE "${_xtp_link}")
        endif()
    endforeach()
    set_target_properties(demo_xtp_md_dump PROPERTIES
        BUILD_WITH_INSTALL_RPATH TRUE
        INSTALL_RPATH "\$ORIGIN"
    )
    if(TARGET ploutus_vendor_libs)
        add_dependencies(demo_xtp_md_dump ploutus_vendor_libs)
    endif()
    add_dependencies(cpp_demos demo_xtp_md_dump)
endif()

# Live REM MD dump — requires vendor SDK (src/adapters/rem/v2.0.3.51/lib/)
if(TARGET rem)
    add_executable(demo_rem_md_dump demo_rem_md_dump.cpp)
    ploutus_apply_common_compile_options(demo_rem_md_dump)
    target_include_directories(demo_rem_md_dump PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
        ${PLOUTUS_ADAPTERS_DIR}/rem
        ${PLOUTUS_ADAPTERS_DIR}/rem/v2.0.3.51/include
    )
    target_link_libraries(demo_rem_md_dump PRIVATE rem protobuf::libprotobuf)
    ploutus_link_boost_filesystem(demo_rem_md_dump PRIVATE)
    foreach(_rem_so
        ${PLOUTUS_ADAPTERS_DIR}/rem/v2.0.3.51/lib/libEESQuoteApi.so
        ${PLOUTUS_ADAPTERS_DIR}/rem/v2.0.3.51/lib/libEESTraderApi.so)
        ploutus_resolve_vendor_link_path("${_rem_so}" _rem_link)
        if(_rem_link)
            get_filename_component(_rem_libdir "${_rem_link}" DIRECTORY)
            target_link_options(demo_rem_md_dump PRIVATE "-Wl,-rpath-link,${_rem_libdir}")
            target_link_libraries(demo_rem_md_dump PRIVATE "${_rem_link}")
        endif()
    endforeach()
    set_target_properties(demo_rem_md_dump PROPERTIES
        BUILD_WITH_INSTALL_RPATH TRUE
        INSTALL_RPATH "\$ORIGIN"
    )
    if(TARGET ploutus_vendor_libs)
        add_dependencies(demo_rem_md_dump ploutus_vendor_libs)
    endif()
    add_dependencies(cpp_demos demo_rem_md_dump)
endif()

# Live USTP MD dump — requires vendor SDK (src/adapters/ustp/v2.00-P01/lib/)
if(TARGET ustp)
    add_executable(demo_ustp_md_dump demo_ustp_md_dump.cpp)
    ploutus_apply_common_compile_options(demo_ustp_md_dump)
    target_include_directories(demo_ustp_md_dump PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
        ${PLOUTUS_ADAPTERS_DIR}/ustp
        ${PLOUTUS_ADAPTERS_DIR}/ustp/v2.00-P01/include
    )
    target_link_libraries(demo_ustp_md_dump PRIVATE ustp protobuf::libprotobuf)
    ploutus_link_boost_filesystem(demo_ustp_md_dump PRIVATE)
    foreach(_ustp_so
        ${PLOUTUS_ADAPTERS_DIR}/ustp/v2.00-P01/lib/libUSTPmduserapi.so
        ${PLOUTUS_ADAPTERS_DIR}/ustp/v2.00-P01/lib/libUSTPtraderapi.so)
        ploutus_resolve_vendor_link_path("${_ustp_so}" _ustp_link)
        if(_ustp_link)
            get_filename_component(_ustp_libdir "${_ustp_link}" DIRECTORY)
            target_link_options(demo_ustp_md_dump PRIVATE "-Wl,-rpath-link,${_ustp_libdir}")
            target_link_libraries(demo_ustp_md_dump PRIVATE "${_ustp_link}")
        endif()
    endforeach()
    set_target_properties(demo_ustp_md_dump PROPERTIES
        BUILD_WITH_INSTALL_RPATH TRUE
        INSTALL_RPATH "\$ORIGIN"
    )
    if(TARGET ploutus_vendor_libs)
        add_dependencies(demo_ustp_md_dump ploutus_vendor_libs)
    endif()
    add_dependencies(cpp_demos demo_ustp_md_dump)
endif()

# L2 / depth MD dump — at least one L2 adapter must be built (see demo_md_l2_dump.cpp)
set(_ploutus_l2_md_adapters remd oes sipui oescap ustpl2 gxl2p dcel2 gxmd dfitc)
set(_l2_demo_libs "")
set(_l2_demo_defs "")
foreach(_l2_a IN LISTS _ploutus_l2_md_adapters)
    if(TARGET ${_l2_a})
        list(APPEND _l2_demo_libs ${_l2_a})
        string(TOUPPER "${_l2_a}" _l2_u)
        list(APPEND _l2_demo_defs "PLOUTUS_DEMO_L2_${_l2_u}=1")
    endif()
endforeach()
if(_l2_demo_libs)
    add_executable(demo_md_l2_dump demo_md_l2_dump.cpp)
    ploutus_apply_common_compile_options(demo_md_l2_dump)
    target_compile_definitions(demo_md_l2_dump PRIVATE ${_l2_demo_defs})
    target_include_directories(demo_md_l2_dump PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
        ${PLOUTUS_ADAPTERS_DIR}
    )
    target_link_libraries(demo_md_l2_dump PRIVATE ${_l2_demo_libs} protobuf::libprotobuf)
    ploutus_link_boost_filesystem(demo_md_l2_dump PRIVATE)
  foreach(_l2_so IN ITEMS
        "${PLOUTUS_ADAPTERS_DIR}/remd/v1.0/lib/libremd_api.so"
        "${PLOUTUS_ADAPTERS_DIR}/oes/v0.15.5.4-20180222/lib/liboes_api.so"
        "${PLOUTUS_ADAPTERS_DIR}/sipui/sipui_20190118/lib/libsipui2x64.so"
        "${PLOUTUS_ADAPTERS_DIR}/oescap/v0.1/lib/liboescap_api.so"
        "${PLOUTUS_ADAPTERS_DIR}/ustpl2/v0.1/lib/libustpl2_api.so"
        "${PLOUTUS_ADAPTERS_DIR}/gxl2p/v0.1/lib/libcffexl2_api.so"
        "${PLOUTUS_ADAPTERS_DIR}/dcel2/v0.1/lib/libdcel2_api.so"
        "${PLOUTUS_ADAPTERS_DIR}/gxmd/v0.1/lib/libgxmd_api.so"
        "${PLOUTUS_ADAPTERS_DIR}/dfitc/l2v1.1.5.1/lib/liblevel2Api.so"
        "${PLOUTUS_ADAPTERS_DIR}/dfitc/v1.4.1.5/lib/libDFITCMdApi_EN.so"
        "${PLOUTUS_ADAPTERS_DIR}/dfitc/v1.4.1.5/lib/libDFITCTraderApi_EN.so"
        "${PLOUTUS_ADAPTERS_DIR}/dfitc/x1v1.5.0.11/lib/libx1_dfitc_api.so")
        ploutus_resolve_vendor_link_path("${_l2_so}" _l2_link)
        if(_l2_link)
            get_filename_component(_l2_libdir "${_l2_link}" DIRECTORY)
            target_link_options(demo_md_l2_dump PRIVATE "-Wl,-rpath-link,${_l2_libdir}")
            target_link_libraries(demo_md_l2_dump PRIVATE "${_l2_link}")
        endif()
    endforeach()
    set_target_properties(demo_md_l2_dump PROPERTIES
        BUILD_WITH_INSTALL_RPATH TRUE
        INSTALL_RPATH "\$ORIGIN"
    )
    if(TARGET ploutus_vendor_libs)
        add_dependencies(demo_md_l2_dump ploutus_vendor_libs)
    endif()
    add_dependencies(cpp_demos demo_md_l2_dump)
endif()

# AMQP market-data server/client — requires RabbitMQ (see demo_amqsvr.cpp / demo_amqmd.cpp)
if(TARGET amqp_svr)
    add_executable(demo_amqsvr demo_amqsvr.cpp)
    ploutus_apply_common_compile_options(demo_amqsvr)
    target_include_directories(demo_amqsvr PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
        ${PLOUTUS_REPO_ROOT}/src/middleware
    )
    target_link_libraries(demo_amqsvr PRIVATE amqp_svr ploutus_core protobuf::libprotobuf)
    ploutus_link_rabbitmq(demo_amqsvr PRIVATE)
    ploutus_link_boost_filesystem(demo_amqsvr PRIVATE)
    add_dependencies(cpp_demos demo_amqsvr)

    add_executable(demo_amqmd demo_amqmd.cpp)
    ploutus_apply_common_compile_options(demo_amqmd)
    target_include_directories(demo_amqmd PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
        ${PLOUTUS_REPO_ROOT}/src/middleware
    )
    target_link_libraries(demo_amqmd PRIVATE amqp_svr protobuf::libprotobuf)
    ploutus_link_rabbitmq(demo_amqmd PRIVATE)
    ploutus_link_boost_filesystem(demo_amqmd PRIVATE)
    add_dependencies(cpp_demos demo_amqmd)
endif()

# CTP Md -> AMQP publisher (production amqsvr.py path; see demo_amqsvr for MdReplayer)
if(TARGET amqp_svr AND TARGET ctp)
    add_executable(demo_amqsvr_ctp demo_amqsvr_ctp.cpp)
    ploutus_apply_common_compile_options(demo_amqsvr_ctp)
    target_include_directories(demo_amqsvr_ctp PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
        ${PLOUTUS_REPO_ROOT}/src/middleware
        ${PLOUTUS_ADAPTERS_DIR}/ctp
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/include
    )
    target_link_libraries(demo_amqsvr_ctp PRIVATE amqp_svr ctp ploutus_core protobuf::libprotobuf)
    ploutus_link_rabbitmq(demo_amqsvr_ctp PRIVATE)
    ploutus_link_boost_filesystem(demo_amqsvr_ctp PRIVATE)
    foreach(_ctp_so
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/thostmduserapi_se.so
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/thosttraderapi_se.so
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/LinuxDataCollect.so)
        ploutus_resolve_vendor_link_path("${_ctp_so}" _ctp_link)
        if(_ctp_link)
            get_filename_component(_ctp_libdir "${_ctp_link}" DIRECTORY)
            target_link_options(demo_amqsvr_ctp PRIVATE "-Wl,-rpath-link,${_ctp_libdir}")
            target_link_libraries(demo_amqsvr_ctp PRIVATE "${_ctp_link}")
        endif()
    endforeach()
    set_target_properties(demo_amqsvr_ctp PROPERTIES
        BUILD_WITH_INSTALL_RPATH TRUE
        INSTALL_RPATH "\$ORIGIN"
    )
    if(TARGET ploutus_vendor_libs)
        add_dependencies(demo_amqsvr_ctp ploutus_vendor_libs)
    endif()
    add_dependencies(cpp_demos demo_amqsvr_ctp)
endif()

# ZeroMQ market-data server/client — see demo_zmqsvr.cpp / demo_zmqmd.cpp
if(TARGET zmq_svr)
    add_executable(demo_zmqsvr demo_zmqsvr.cpp)
    ploutus_apply_common_compile_options(demo_zmqsvr)
    target_include_directories(demo_zmqsvr PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
        ${PLOUTUS_REPO_ROOT}/src/middleware
    )
    target_link_libraries(demo_zmqsvr PRIVATE zmq_svr ploutus_core protobuf::libprotobuf)
    ploutus_link_zmq(demo_zmqsvr PRIVATE)
    ploutus_link_boost_filesystem(demo_zmqsvr PRIVATE)
    add_dependencies(cpp_demos demo_zmqsvr)

    add_executable(demo_zmqmd demo_zmqmd.cpp)
    ploutus_apply_common_compile_options(demo_zmqmd)
    target_include_directories(demo_zmqmd PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
        ${PLOUTUS_REPO_ROOT}/src/middleware
    )
    target_link_libraries(demo_zmqmd PRIVATE zmq_svr protobuf::libprotobuf)
    ploutus_link_zmq(demo_zmqmd PRIVATE)
    ploutus_link_boost_filesystem(demo_zmqmd PRIVATE)
    add_dependencies(cpp_demos demo_zmqmd)
endif()

# CTP Md -> ZMQ publisher (production zmqsvr.py path; see demo_zmqsvr for MdReplayer)
if(TARGET zmq_svr AND TARGET ctp)
    add_executable(demo_zmqsvr_ctp demo_zmqsvr_ctp.cpp)
    ploutus_apply_common_compile_options(demo_zmqsvr_ctp)
    target_include_directories(demo_zmqsvr_ctp PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
        ${PLOUTUS_REPO_ROOT}/src/middleware
        ${PLOUTUS_ADAPTERS_DIR}/ctp
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/include
    )
    target_link_libraries(demo_zmqsvr_ctp PRIVATE zmq_svr ctp ploutus_core protobuf::libprotobuf)
    ploutus_link_zmq(demo_zmqsvr_ctp PRIVATE)
    ploutus_link_boost_filesystem(demo_zmqsvr_ctp PRIVATE)
    foreach(_ctp_so
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/thostmduserapi_se.so
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/thosttraderapi_se.so
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/LinuxDataCollect.so)
        ploutus_resolve_vendor_link_path("${_ctp_so}" _ctp_link)
        if(_ctp_link)
            get_filename_component(_ctp_libdir "${_ctp_link}" DIRECTORY)
            target_link_options(demo_zmqsvr_ctp PRIVATE "-Wl,-rpath-link,${_ctp_libdir}")
            target_link_libraries(demo_zmqsvr_ctp PRIVATE "${_ctp_link}")
        endif()
    endforeach()
    set_target_properties(demo_zmqsvr_ctp PROPERTIES
        BUILD_WITH_INSTALL_RPATH TRUE
        INSTALL_RPATH "\$ORIGIN"
    )
    if(TARGET ploutus_vendor_libs)
        add_dependencies(demo_zmqsvr_ctp ploutus_vendor_libs)
    endif()
    add_dependencies(cpp_demos demo_zmqsvr_ctp)
endif()
