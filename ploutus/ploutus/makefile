SRCS := \
	time/clock_time_t.cpp \
	time/clock_range_t.cpp \
	time/calendar_time_t.cpp \
	time/trading_hours_t.cpp \
	utils/csv_t.cpp \
	utils/date_serializer_t.cpp \
	utils/line_serializer_t.cpp \
	utils/signal_parser_t.cpp \
	utils/symbol_parser_t.cpp \
	utils/strategy_parser_t.cpp \
	utils/risk_parser_t.cpp \
	utils/conf_parser_t.cpp \
	utils/data_analyzer_t.cpp \
	utils/closure_t.cpp \
	exchange/md_monitor_t.cpp \
	db/filesys/db_t.cpp \
	db/filesys/storage_t.cpp \
	db/filesys/journal_t.cpp \
	db/db_i.cpp \
	db/storage_i.cpp \
	db/journal_i.cpp \
	db/entry_i.cpp \
	protobuf/market_data_t.proto \
	protobuf/order_t.proto \
	protobuf/query_t.proto \
	protobuf/signal_t.proto \
	protobuf/market_update_t.proto \
	protobuf/signal_update_t.proto \
	protobuf/subscription_t.proto \
	protobuf/order_result_op_t.cpp \
	protobuf/db_t.cpp \
	log/logger_t.cpp \
	conf/conf_t.cpp \
	os/timer_i.cpp \
	os/fstream.cpp \
	os/string_s.cpp \
	pricer/bar_t.cpp \
	pricer/tick_dumper_t.cpp \
	pricer/query_dumper_t.cpp \
	pricer/cond_trader_t.cpp \
	pricer/callback_pricer_t.cpp \
	pricer/callback_market_t.cpp \
	pricer/callback_trader_t.cpp \
	pricer/tick_t.cpp \
	pricer/strategy/regression_t.cpp \
	pricer/strategy/test_place_order_t.cpp \
	pricer/strategy/delay_test_t.cpp \
	pricer/strategy/signal_dumper_t.cpp \
	pricer/strategy/model_dumper_t.cpp \
	pricer/strategy/position_monitor_t.cpp \
	pricer/strategy/order_handler_t.cpp \
	pricer/strategy/losswin_handler_t.cpp \
	pricer/strategy/subscriber_t.cpp \
	pricer/strategy/regression_t_take_init.cpp \
	pricer/strategy/regression_t_take_logic.cpp \
	pricer/strategy/regression_t_pats_logic.cpp \
	pricer/strategy/regression_t_fast_logic.cpp \
	pricer/strategy/regression_t_swing_logic.cpp \
	pricer/strategy/regression_t_bar_interval_init.cpp \
	pricer/strategy/regression_t_bar_interval_logic.cpp \
	pricer/strategy/regression_t_volume_reverse_init.cpp \
	pricer/strategy/regression_t_volume_reverse_logic.cpp \
	pricer/strategy/regression_t_volume_bar_init.cpp \
	pricer/strategy/regression_t_volume_bar_logic.cpp \
	pricer/strategy/regression_t_top_init.cpp \
	pricer/strategy/regression_t_top_logic.cpp \
	pricer/strategy/regression_t_daily_init.cpp \
	pricer/strategy/regression_t_daily_logic.cpp \
	pricer/strategy/regression_t_bartop_init.cpp \
	pricer/strategy/regression_t_bartop_logic.cpp \
	pricer/strategy/regression_t_intraday_volume_init.cpp \
	pricer/strategy/regression_t_intraday_volume_logic.cpp \
    pricer/strategy/regression_t_initialization.cpp \
	bridge/bridge_t.cpp \
	bridge/bridge_marketdata_t.cpp \
	bridge/regression_t.cpp \
	bridge/regressionv3_t.cpp \
	bridge/regression_fast_t.cpp \
	i/serializer_i.cpp \
	i/serializable_i.cpp \
	exchange/td_rander_t.cpp \
	exchange/td_sim_i.cpp \
	exchange/td_market_t.cpp \
	exchange/td_console_t.cpp \
	exchange/td_pats_t.cpp \
	exchange/md_replayer_t.cpp \
	signal/map_reducer_t.cpp \
	signal/signal_server_t.cpp \
	signal/merger_t.cpp \
	signal/cacher_t.cpp \
	signal/pinger_t.cpp \
	signal/calc_t.cpp \
	signal/algorithm_factory_t.cpp \
	signal/algorithm/algorithm_i.cpp \
	signal/algorithm/bv_t.cpp \
	signal/algorithm/rel_t.cpp \
	signal/algorithm/ret_t.cpp \
	signal/algorithm/tv_t.cpp \
	signal/algorithm/vi_t.cpp \
	signal/algorithm/wd_t.cpp \
	signal/algorithm/dv_t.cpp \
	signal/algorithm/ov_t.cpp \
	signal/algorithm/do_t.cpp \
	signal/algorithm/ts_t.cpp \
	signal/algorithm/bo_t.cpp \
	signal/algorithm/bd_t.cpp \
	trade/order_handler_i.cpp \
	trade/position_manage_t.cpp \
	trade/self_trade_checker_t.cpp \
	trade/order_manage_t.cpp \
	trade/strategy_manager_t.cpp \
	trade/trade_server_t.cpp \
	trade/self_trader_t.cpp

TARGET := libploutus.a

include ../rules.mak

target: $(addsuffix _pb2.py,$(addprefix $(BUILD)/scripts/protobuf/,$(basename $(notdir $(wildcard protobuf/*.proto)))))
$(warning 'target: $(target)')

$(BUILD)/scripts/protobuf/%_pb2.py: protobuf/%.proto
	@echo generating $@
	@mkdir -p $(dir $@)
	@protoc --python_out=$(BUILD)/scripts/ $<

