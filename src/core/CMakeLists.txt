# src/core 编成三个静态库，依赖只能是 实盘 → 核心、回测 → 核心，实盘和回测互不依赖：
#   ploutus_core      libploutus_core.a      两边都用：时间、日志、配置、Protobuf、策略、信号、Ts、运行时、工具类
#   ploutus_live      libploutus_live.a      只给实盘：多路行情合并；柜台模板 exchange/ftdc/ 是头文件，适配器链这个库
#   ploutus_backtest  libploutus_backtest.a  只给回测：仿真柜台、行情回放、bridge
# 汇总库 libploutus.a（目标 ploutus_all）= 三者合在一起，留给仓库外还按旧名链接的工程，仓库内不链它。
# 每个库由同名 _objs 对象库打包，汇总库复用同一批 .o，不重复编译。

set(_ploutus_core_srcs
    time/clock_range_t.cpp
    time/calendar_time_t.cpp
    time/trading_hours_t.cpp
    utils/csv_t.cpp
    utils/date_serializer_t.cpp
    utils/line_serializer_t.cpp
    utils/signal_parser_t.cpp
    utils/symbol_parser_t.cpp
    utils/strategy_parser_t.cpp
    utils/conf_parser_t.cpp
    utils/data_analyzer_t.cpp
    utils/closure_t.cpp
    utils/gbk_to_utf8.cpp
    exchange/md_monitor_t.cpp
    db/filesys/db_t.cpp
    db/filesys/storage_t.cpp
    db/filesys/journal_t.cpp
    db/db_i.cpp
    db/entry_i.cpp
    db/storage_i.cpp
    db/journal_i.cpp
    protobuf/db_t.cpp
    protobuf/order_result_ops.cpp
    log/logger_t.cpp
    conf/conf_t.cpp
    json/json.cpp
    os/timer_i.cpp
    os/string_s.cpp
    pricer/bar_t.cpp
    tools/tick_dumper_t.cpp
    tools/query_dumper_t.cpp
    tools/cond_trader_t.cpp
    tools/callback_pricer_t.cpp
    tools/callback_market_t.cpp
    tools/callback_trader_t.cpp
    pricer/tick_t.cpp
    pricer/strategy/regression_t.cpp
    pricer/strategy/strategy_engine_t.cpp
    pricer/strategy/signal_dumper_t.cpp
    pricer/strategy/model_dumper_t.cpp
    pricer/strategy/position_monitor_t.cpp
    pricer/strategy/order_handler_t.cpp
    pricer/strategy/losswin_handler_t.cpp
    pricer/strategy/subscriber_t.cpp
    pricer/strategy/regression_t_initialization.cpp
    pricer/strategy/pricer_mode_t.cpp
    pricer/strategy/modes/take_mode_t.cpp
    pricer/strategy/modes/fast_mode_t.cpp
    pricer/strategy/modes/pats_mode_t.cpp
    pricer/strategy/modes/swing_mode_t.cpp
    pricer/strategy/modes/bar_interval_mode_t.cpp
    pricer/strategy/modes/volume_reverse_mode_t.cpp
    pricer/strategy/modes/volume_bar_mode_t.cpp
    pricer/strategy/modes/top_mode_t.cpp
    pricer/strategy/modes/daily_mode_t.cpp
    pricer/strategy/modes/bartop_mode_t.cpp
    pricer/strategy/modes/intraday_volume_mode_t.cpp
    interface/serializer_i.cpp
    interface/serializable_i.cpp
    tools/td_console_t.cpp
    signal/map_reducer_t.cpp
    signal/signal_server_t.cpp
    signal/merger_t.cpp
    signal/cacher_t.cpp
    signal/pinger_t.cpp
    signal/calc_t.cpp
    signal/algorithm_factory_t.cpp
    signal/algorithm/algorithm_i.cpp
    signal/algorithm/bv_t.cpp
    signal/algorithm/rel_t.cpp
    signal/algorithm/ret_t.cpp
    signal/algorithm/tv_t.cpp
    signal/algorithm/vi_t.cpp
    signal/algorithm/wd_t.cpp
    signal/algorithm/dv_t.cpp
    signal/algorithm/ov_t.cpp
    signal/algorithm/do_t.cpp
    signal/algorithm/ts_t.cpp
    signal/algorithm/bo_t.cpp
    signal/algorithm/bd_t.cpp
    runtime/actor_t.cpp
    runtime/engine_t.cpp
    monitor/alert_center_t.cpp
    trade/ledger/order_types_t.cpp
    trade/risk/risk_config_t.cpp
    trade/risk/order_rules_t.cpp
    trade/ledger/order_ledger_t.cpp
    trade/ledger/position_book_t.cpp
    trade/ledger/margin_book_t.cpp
    trade/order/order_journal_t.cpp
    trade/order/order_router_t.cpp
    trade/order/order_manager_t.cpp
    trade/server/trade_server_t.cpp
    trade/server/trade_server_snapshot.cpp
    trade/server/trade_server_recovery.cpp
    trade/server/trade_server_split.cpp
    trade/server/trade_server_reconcile.cpp
    trade/server/trade_server_guard.cpp
    trade/server/trade_server_session.cpp
    trade/risk/account_guard_t.cpp
    trade/order/split_order_t.cpp
    trade/self_trade/self_trader_t.cpp
)

set(_ploutus_live_srcs
    exchange/md_merger_t.cpp
)

set(_ploutus_backtest_srcs
    backtest/exchange/td_sim_i.cpp
    backtest/exchange/td_market_t.cpp
    backtest/exchange/td_pats_t.cpp
    backtest/exchange/td_rander_t.cpp
    backtest/exchange/md_replayer_t.cpp
    backtest/bridge/bridge_t.cpp
    backtest/bridge/bridge_marketdata_t.cpp
    backtest/bridge/regression_host_t.cpp
    backtest/bridge/regression_v3_t.cpp
    backtest/bridge/regression_fast_t.cpp
)

set(_ploutus_proto_files
    protobuf/market_data_t.proto
    protobuf/order_t.proto
    protobuf/query_t.proto
    protobuf/signal_t.proto
    protobuf/market_update_t.proto
    protobuf/signal_update_t.proto
    protobuf/subscription_t.proto
)

# 建 <name>_objs 对象库和打包它的静态库 <name>
function(ploutus_core_part name)
    add_library(${name}_objs OBJECT ${ARGN})
    ploutus_apply_common_compile_options(${name}_objs)
    # protobuf 生成的头文件在 descriptor 宏里有多余的 ';'，-Wpedantic 会报
    target_compile_options(${name}_objs PRIVATE -Wno-pedantic)
    add_library(${name} STATIC)
    target_link_libraries(${name} PUBLIC ${name}_objs)
endfunction()

ploutus_core_part(ploutus_core ${_ploutus_core_srcs})
ploutus_protobuf_generate_cpp(ploutus_core_objs ${CMAKE_CURRENT_SOURCE_DIR} ${_ploutus_proto_files})
target_include_directories(ploutus_core_objs PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}
    ${PLOUTUS_PUBLIC_INCLUDE_DIR}
)
# 行情分发用的 SPSC 无锁队列（自研，原样放在 thirdparty/spsc，不格式化）：按 SYSTEM 引入，不对它报告警
target_include_directories(ploutus_core_objs SYSTEM PUBLIC "${PLOUTUS_THIRDPARTY_DIR}/spsc")
if(PLOUTUS_SPDLOG_HEADER_ONLY)
    target_link_libraries(ploutus_core_objs PUBLIC spdlog::spdlog_header_only)
else()
    target_link_libraries(ploutus_core_objs PUBLIC spdlog::spdlog)
endif()
target_link_libraries(ploutus_core_objs PUBLIC
    Threads::Threads
    protobuf::libprotobuf
    simdjson::simdjson
    disruptor::disruptor
)
ploutus_link_boost_filesystem(ploutus_core_objs PUBLIC)

ploutus_core_part(ploutus_live ${_ploutus_live_srcs})
target_link_libraries(ploutus_live_objs PUBLIC ploutus_core)

ploutus_core_part(ploutus_backtest ${_ploutus_backtest_srcs})
target_link_libraries(ploutus_backtest_objs PUBLIC ploutus_core)

add_library(ploutus_all STATIC)
target_link_libraries(ploutus_all PRIVATE ploutus_core_objs ploutus_live_objs ploutus_backtest_objs)
set_target_properties(ploutus_all PROPERTIES OUTPUT_NAME ploutus)

# Python protobuf: --python_out=${CMAKE_BINARY_DIR} + package ploutus.protobuf -> build/ploutus/protobuf/
set(_py_proto_out "${CMAKE_BINARY_DIR}")
set(_py_proto_pkg "${PLOUTUS_RUNTIME_DIR}/protobuf")
ploutus_protobuf_generate_python(_ploutus_py_pb2
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${_py_proto_out}
    ${_ploutus_proto_files}
)

add_custom_command(
    OUTPUT "${_py_proto_pkg}/__init__.py"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_py_proto_pkg}"
    COMMAND ${CMAKE_COMMAND} -E touch "${_py_proto_pkg}/__init__.py"
    DEPENDS ${_ploutus_py_pb2}
)

add_custom_target(ploutus_py_protobuf
    DEPENDS ${_ploutus_py_pb2} "${_py_proto_pkg}/__init__.py"
)
