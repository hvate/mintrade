
set(CMAKE_CXX_STANDARD 11)

set(amqp_srcs
	msg_t.cpp
	utils.cpp
	channel_t.cpp
	md_server_t.cpp
	md_exchange_t.cpp
	)


add_library(amqp_svr ${amqp_srcs})
target_link_libraries(amqp_svr rabbitmq)
