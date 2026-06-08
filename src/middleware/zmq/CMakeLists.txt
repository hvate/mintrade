include(${PLOUTUS_PROJECT_DIR}/cmake/PloutusAdapter.cmake)

ploutus_add_adapter_static(
    NAME zmq_svr
    SRCS
        die.cpp
        channel_t.cpp
        md_exchange_t.cpp
        md_server_t.cpp
    INCS ${CMAKE_CURRENT_SOURCE_DIR}
)

ploutus_link_zmq(zmq_svr PUBLIC)
