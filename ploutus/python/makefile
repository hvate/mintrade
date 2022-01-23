
SRCS := db.cpp log.cpp mkt.cpp prc.cpp conf.cpp backtest.cpp simulator.cpp callback.cpp order_handler.cpp

DEPS := ../ploutus ../dfitc ../rem ../xtp ../ctp ../ustp ../htjs ../gva ../ma ../amqp ../zmq ../wind ../wind_high ../oes ../sipui ../remd ../hxmd ../gxmd ../gxl2p ../ustpl2 ../dcel2 ../oescap
LIBS := zmq_svr dfitc x1_dfitc_api DFITCMdApi_EN DFITCTraderApi_EN level2Api amqp_svr wind windHigh oes sipui rem remd hxmd gxmd gxl2p ustpl2 dcel2 oescap xtp ctp ustp htjs gva ma ploutus protobuf boost_thread boost_filesystem boost_date_time fixapi_x64 libTDFAPI_v2.7.so oes_api sipui2x64 remd_api hxmd_api gxmd_api dcel2_api oescap_api cffexl2_api ustpl2_api EESTraderApi EESQuoteApi xtpquoteapiD xtptraderapiD thostmduserapi_se.so thosttraderapi_se.so USTPmduserapi USTPtraderapi HTmduserSHFE maCliApi maMktData xsdk Objects encrypt rabbitmq zmq jsoncpp ffi dl uuid

TARGET := libc_mod.so

INCS := ..

include ../rules.mak
