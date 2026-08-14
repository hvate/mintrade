# C++ backtest / replay demos — one executable per .cpp in this directory.
# Copyright 2026 Hvate

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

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
    demo_place_order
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
    ploutus_set_cpp_demo_output(${_demo})
endforeach()

add_custom_target(cpp_demos DEPENDS ${_ploutus_cpp_demos})

# Live CTP demos — require vendor SDK (src/adapters/ctp/v6.3.15/lib/)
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
        ploutus_link_vendor_so(demo_ctp_live "${_ctp_so}")
    endforeach()
    ploutus_set_cpp_demo_vendor(demo_ctp_live)
    if(TARGET ploutus_vendor_libs)
        add_dependencies(demo_ctp_live ploutus_vendor_libs)
    endif()
    add_dependencies(cpp_demos demo_ctp_live)

    # CTP Md -> Signal Server -> text PUB_SIG log (no Td / strategy)
    add_executable(demo_ctp_signal_live demo_ctp_signal_live.cpp)
    ploutus_apply_common_compile_options(demo_ctp_signal_live)
    target_include_directories(demo_ctp_signal_live PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
        ${PLOUTUS_ADAPTERS_DIR}/ctp
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/include
    )
    target_link_libraries(demo_ctp_signal_live PRIVATE ctp ploutus_core protobuf::libprotobuf)
    ploutus_link_boost_filesystem(demo_ctp_signal_live PRIVATE)
    foreach(_ctp_so
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/thostmduserapi_se.so
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/thosttraderapi_se.so
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/LinuxDataCollect.so)
        ploutus_link_vendor_so(demo_ctp_signal_live "${_ctp_so}")
    endforeach()
    ploutus_set_cpp_demo_vendor(demo_ctp_signal_live)
    if(TARGET ploutus_vendor_libs)
        add_dependencies(demo_ctp_signal_live ploutus_vendor_libs)
    endif()
    add_dependencies(cpp_demos demo_ctp_signal_live)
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
        ploutus_link_vendor_so(demo_xtp_md_dump "${_xtp_so}")
    endforeach()
    ploutus_set_cpp_demo_vendor(demo_xtp_md_dump)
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
        ploutus_link_vendor_so(demo_rem_md_dump "${_rem_so}")
    endforeach()
    ploutus_set_cpp_demo_vendor(demo_rem_md_dump)
    if(TARGET ploutus_vendor_libs)
        add_dependencies(demo_rem_md_dump ploutus_vendor_libs)
    endif()
    add_dependencies(cpp_demos demo_rem_md_dump)

    add_executable(demo_rem_td_query demo_rem_td_query.cpp)
    ploutus_apply_common_compile_options(demo_rem_td_query)
    target_include_directories(demo_rem_td_query PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
        ${PLOUTUS_ADAPTERS_DIR}/rem
        ${PLOUTUS_ADAPTERS_DIR}/rem/v2.0.3.51/include
    )
    target_link_libraries(demo_rem_td_query PRIVATE rem protobuf::libprotobuf)
    ploutus_link_boost_filesystem(demo_rem_td_query PRIVATE)
    foreach(_rem_so
        ${PLOUTUS_ADAPTERS_DIR}/rem/v2.0.3.51/lib/libEESQuoteApi.so
        ${PLOUTUS_ADAPTERS_DIR}/rem/v2.0.3.51/lib/libEESTraderApi.so)
        ploutus_link_vendor_so(demo_rem_td_query "${_rem_so}")
    endforeach()
    ploutus_set_cpp_demo_vendor(demo_rem_td_query)
    if(TARGET ploutus_vendor_libs)
        add_dependencies(demo_rem_td_query ploutus_vendor_libs)
    endif()
    add_dependencies(cpp_demos demo_rem_td_query)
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
        ploutus_link_vendor_so(demo_ustp_md_dump "${_ustp_so}")
    endforeach()
    ploutus_set_cpp_demo_vendor(demo_ustp_md_dump)
    if(TARGET ploutus_vendor_libs)
        add_dependencies(demo_ustp_md_dump ploutus_vendor_libs)
    endif()
    add_dependencies(cpp_demos demo_ustp_md_dump)
endif()

# Live OES MD dump — requires vendor SDK (src/adapters/oes/v0.15.5.4-20180222/lib/)
if(TARGET oes)
    add_executable(demo_oes_md_dump demo_oes_md_dump.cpp)
    ploutus_apply_common_compile_options(demo_oes_md_dump)
    target_include_directories(demo_oes_md_dump PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
        ${PLOUTUS_ADAPTERS_DIR}/oes
        ${PLOUTUS_ADAPTERS_DIR}/oes/v0.15.5.4-20180222/include
    )
    target_link_libraries(demo_oes_md_dump PRIVATE oes protobuf::libprotobuf)
    ploutus_link_boost_filesystem(demo_oes_md_dump PRIVATE)
    ploutus_link_vendor_so(demo_oes_md_dump
        "${PLOUTUS_ADAPTERS_DIR}/oes/v0.15.5.4-20180222/lib/liboes_api.so")
    ploutus_set_cpp_demo_vendor(demo_oes_md_dump)
    if(TARGET ploutus_vendor_libs)
        add_dependencies(demo_oes_md_dump ploutus_vendor_libs)
    endif()
    add_dependencies(cpp_demos demo_oes_md_dump)
endif()

# Live DFITC XSPEED MD dump — requires all three DFITC SDK trees
if(TARGET dfitc)
    add_executable(demo_dfitc_md_dump demo_dfitc_md_dump.cpp)
    ploutus_apply_common_compile_options(demo_dfitc_md_dump)
    target_include_directories(demo_dfitc_md_dump PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLOUTUS_PUBLIC_INCLUDE_DIR}
        ${CMAKE_BINARY_DIR}/ploutus_core
        ${PLOUTUS_ADAPTERS_DIR}/dfitc
        ${PLOUTUS_ADAPTERS_DIR}/dfitc/v1.4.1.5/include
        ${PLOUTUS_ADAPTERS_DIR}/dfitc/l2v1.1.5.1/include
        ${PLOUTUS_ADAPTERS_DIR}/dfitc/x1v1.5.0.11/include
    )
    target_link_libraries(demo_dfitc_md_dump PRIVATE dfitc protobuf::libprotobuf)
    ploutus_link_boost_filesystem(demo_dfitc_md_dump PRIVATE)
    foreach(_dfitc_so IN ITEMS
        "${PLOUTUS_ADAPTERS_DIR}/dfitc/v1.4.1.5/lib/libDFITCMdApi_EN.so"
        "${PLOUTUS_ADAPTERS_DIR}/dfitc/v1.4.1.5/lib/libDFITCTraderApi_EN.so"
        "${PLOUTUS_ADAPTERS_DIR}/dfitc/x1v1.5.0.11/lib/libx1_dfitc_api.so"
        "${PLOUTUS_ADAPTERS_DIR}/dfitc/l2v1.1.5.1/lib/liblevel2Api.so")
        ploutus_link_vendor_so(demo_dfitc_md_dump "${_dfitc_so}")
    endforeach()
    ploutus_set_cpp_demo_vendor(demo_dfitc_md_dump)
    if(TARGET ploutus_vendor_libs)
        add_dependencies(demo_dfitc_md_dump ploutus_vendor_libs)
    endif()
    add_dependencies(cpp_demos demo_dfitc_md_dump)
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
    foreach(_l2_a IN LISTS _l2_demo_libs)
        if(_l2_a STREQUAL "remd")
            ploutus_link_vendor_so(demo_md_l2_dump
                "${PLOUTUS_ADAPTERS_DIR}/remd/v1.0/lib/libremd_api.so")
        elseif(_l2_a STREQUAL "oes")
            ploutus_link_vendor_so(demo_md_l2_dump
                "${PLOUTUS_ADAPTERS_DIR}/oes/v0.15.5.4-20180222/lib/liboes_api.so")
        elseif(_l2_a STREQUAL "sipui")
            ploutus_link_vendor_so(demo_md_l2_dump
                "${PLOUTUS_ADAPTERS_DIR}/sipui/sipui_20190118/lib/libsipui2x64.so")
        elseif(_l2_a STREQUAL "oescap")
            ploutus_link_vendor_so(demo_md_l2_dump
                "${PLOUTUS_ADAPTERS_DIR}/oescap/v0.1/lib/liboescap_api.so")
        elseif(_l2_a STREQUAL "ustpl2")
            ploutus_link_vendor_so(demo_md_l2_dump
                "${PLOUTUS_ADAPTERS_DIR}/ustpl2/v0.1/lib/libustpl2_api.so")
        elseif(_l2_a STREQUAL "gxl2p")
            ploutus_link_vendor_so(demo_md_l2_dump
                "${PLOUTUS_ADAPTERS_DIR}/gxl2p/v0.1/lib/libcffexl2_api.so")
        elseif(_l2_a STREQUAL "dcel2")
            ploutus_link_vendor_so(demo_md_l2_dump
                "${PLOUTUS_ADAPTERS_DIR}/dcel2/v0.1/lib/libdcel2_api.so")
        elseif(_l2_a STREQUAL "gxmd")
            ploutus_link_vendor_so(demo_md_l2_dump
                "${PLOUTUS_ADAPTERS_DIR}/gxmd/v0.1/lib/libgxmd_api.so")
        elseif(_l2_a STREQUAL "dfitc")
            foreach(_dfitc_so IN ITEMS
                "${PLOUTUS_ADAPTERS_DIR}/dfitc/l2v1.1.5.1/lib/liblevel2Api.so"
                "${PLOUTUS_ADAPTERS_DIR}/dfitc/v1.4.1.5/lib/libDFITCMdApi_EN.so"
                "${PLOUTUS_ADAPTERS_DIR}/dfitc/v1.4.1.5/lib/libDFITCTraderApi_EN.so"
                "${PLOUTUS_ADAPTERS_DIR}/dfitc/x1v1.5.0.11/lib/libx1_dfitc_api.so")
                ploutus_link_vendor_so(demo_md_l2_dump "${_dfitc_so}")
            endforeach()
        endif()
    endforeach()
    ploutus_set_cpp_demo_vendor(demo_md_l2_dump)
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
    ploutus_set_cpp_demo_output(demo_amqsvr)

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
    ploutus_set_cpp_demo_output(demo_amqmd)
    add_dependencies(cpp_demos demo_amqsvr demo_amqmd)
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
        ploutus_link_vendor_so(demo_amqsvr_ctp "${_ctp_so}")
    endforeach()
    ploutus_set_cpp_demo_vendor(demo_amqsvr_ctp)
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
    ploutus_set_cpp_demo_output(demo_zmqsvr)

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
    ploutus_set_cpp_demo_output(demo_zmqmd)
    add_dependencies(cpp_demos demo_zmqsvr demo_zmqmd)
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
        ploutus_link_vendor_so(demo_zmqsvr_ctp "${_ctp_so}")
    endforeach()
    ploutus_set_cpp_demo_vendor(demo_zmqsvr_ctp)
    if(TARGET ploutus_vendor_libs)
        add_dependencies(demo_zmqsvr_ctp ploutus_vendor_libs)
    endif()
    add_dependencies(cpp_demos demo_zmqsvr_ctp)
endif()
