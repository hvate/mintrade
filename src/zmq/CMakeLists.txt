
set(CMAKE_CXX_STANDARD 11)
set(zmq_srcs
	die.cpp
	channel_t.cpp
	md_server_t.cpp
	md_exchange_t.cpp
	)


add_library(zmq_svr ${zmq_srcs})
