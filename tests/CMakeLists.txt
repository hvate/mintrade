set(_ut_srcs
    main.cpp
    tsan_suppressions.cpp
    time/time_test.cpp
    time/clock_range_test.cpp
    time/trading_hours_test.cpp
    time/utils_test.cpp
    core/lf_test.cpp
    core/spsc_dispatch_pool_test.cpp
    core/closure_test.cpp
    core/logger_test.cpp
    core/log_throttle_test.cpp
    core/market_data_test.cpp
    conf/conf_test.cpp
    conf/ctp_config_test.cpp
    conf/json_test.cpp
    trade/td_fake.cpp
    md/md_fake.cpp
    trade/td_test.cpp
    md/md_test.cpp
    md/md_merger_test.cpp
    trade/self_trader_test.cpp
    trade/trade_server_test.cpp
    trade/order_ledger_invariant_test.cpp
    trade/order_recovery_test.cpp
    trade/order_split_test.cpp
    trade/order_manager_test.cpp
    trade/risk_config_test.cpp
    trade/position_margin_book_test.cpp
    runtime/actor_test.cpp
    runtime/engine_test.cpp
    monitor/alert_center_test.cpp
    trade/account_guard_test.cpp
    trade/td_session_test.cpp
    trade/td_console_test.cpp
    signal/ss_test.cpp
    signal/ss_lock_test.cpp
    signal/md_cacher_test.cpp
    utils/strategy_parser_test.cpp
    utils/symbol_parser_test.cpp
    utils/signal_parser_test.cpp
    utils/cstr_copy_test.cpp
    utils/parse_number_test.cpp
    utils/gbk_to_utf8_test.cpp
    signal/bv_test.cpp
    strategy/position_monitor_test.cpp
    strategy/order_handler_test.cpp
    strategy/losswin_handler_test.cpp
    strategy/regression_smoke_test.cpp
    strategy/pricer_mode_golden_test.cpp
    strategy/subscriber_ack_test.cpp
    strategy/callback_forward_test.cpp
    strategy/strategy_engine_test.cpp
    strategy/td_fake.cpp
    adapters/td_query_mapping_test.cpp
    adapters/ftdc_md_template_test.cpp
    adapters/ftdc_td_template_test.cpp
    backtest/md_replayer_test.cpp
    backtest/td_pats_test.cpp
    backtest/td_rander_test.cpp
    backtest/bridge_regression_smoke_test.cpp
    backtest/bridge_regression_feed_test.cpp
    backtest/bridge_regressionv3_smoke_test.cpp
    backtest/bridge_t_aggregate_test.cpp
    fix/market_data_request_test.cpp
)

if(TARGET amqp_svr)
    list(APPEND _ut_srcs
        middleware/amqp/msg_t_test.cpp
        middleware/amqp/md_dispatch_test.cpp
    )
endif()
if(TARGET zmq_svr)
    list(APPEND _ut_srcs
        middleware/zmq/msg_t_test.cpp
        middleware/zmq/md_routing_test.cpp
        middleware/zmq/channel_send_test.cpp
    )
endif()
if(TARGET ctp)
    list(APPEND _ut_srcs
        adapters/ctp_md_mapping_test.cpp
        adapters/ctp_order_report_test.cpp
        adapters/ctp_td_exchange_test.cpp
    )
endif()
if(TARGET rem)
    list(APPEND _ut_srcs adapters/rem_md_mapping_test.cpp)
endif()

add_executable(ut ${_ut_srcs})
ploutus_apply_common_compile_options(ut)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # fakeit.hpp（第三方 mock 库）内部有成员函数指针强转
    target_compile_options(ut PRIVATE -Wno-deprecated-declarations -Wno-cast-function-type)
endif()

ploutus_find_catch_v1_dir(_catch_dir)
if(NOT _catch_dir)
    message(FATAL_ERROR
        "Catch2 v1.x single header missing under ${PLOUTUS_THIRDPARTY_DIR}/catch-1.12.2/ — "
        "run: bash thirdparty/fetch-vendor.sh --catch-only")
endif()
get_filename_component(_catch_ver "${_catch_dir}" NAME)
message(STATUS "Catch2 v1.x (tests): ${_catch_ver}")
# Catch 1.x 用 SIGSTKSZ 定义静态数组；glibc >= 2.34 起 SIGSTKSZ 不再是常量，无法编译。
include(CheckCXXSourceCompiles)
check_cxx_source_compiles("#include <csignal>\nstatic char buf[SIGSTKSZ];\nint main() { return buf[0]; }"
    PLOUTUS_SIGSTKSZ_IS_CONSTANT)
if(NOT PLOUTUS_SIGSTKSZ_IS_CONSTANT)
    target_compile_definitions(ut PRIVATE CATCH_CONFIG_NO_POSIX_SIGNALS)
endif()

target_compile_definitions(ut PRIVATE PLOUTUS_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

target_include_directories(ut PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/strategy
    ${PLOUTUS_REPO_ROOT}/src/middleware
    ${PLOUTUS_PUBLIC_INCLUDE_DIR}
    ${CMAKE_BINARY_DIR}/ploutus_core
    ${_catch_dir}
)

target_link_libraries(ut PRIVATE
    ploutus_core
    ploutus_live
    ploutus_backtest
    protobuf::libprotobuf
)

if(TARGET amqp_svr)
    target_link_libraries(ut PRIVATE amqp_svr)
endif()
if(TARGET zmq_svr)
    target_link_libraries(ut PRIVATE zmq_svr)
endif()
if(TARGET ctp)
    target_include_directories(ut PRIVATE
        ${PLOUTUS_ADAPTERS_DIR}/ctp
    )
    target_include_directories(ut SYSTEM PRIVATE ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/include)
    # ctp_td_exchange_test 用假柜台 API 驱动 ctp::td_exchange_t
    target_link_libraries(ut PRIVATE ctp)
    foreach(_ctp_so
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/thosttraderapi_se.so
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/thostmduserapi_se.so
        ${PLOUTUS_ADAPTERS_DIR}/ctp/v6.3.15/lib/LinuxDataCollect.so)
        ploutus_link_vendor_so(ut "${_ctp_so}")
    endforeach()
endif()
if(TARGET rem)
    target_include_directories(ut PRIVATE
        ${PLOUTUS_ADAPTERS_DIR}/rem
    )
    target_include_directories(ut SYSTEM PRIVATE ${PLOUTUS_ADAPTERS_DIR}/rem/v2.0.3.51/include)
endif()

if(FFI_LIBRARY)
    target_link_libraries(ut PRIVATE ${FFI_LIBRARY})
endif()

add_test(NAME ploutus_ut COMMAND ut WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(ploutus_ut PROPERTIES LABELS "unit")
