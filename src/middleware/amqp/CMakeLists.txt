include(${PLOUTUS_PROJECT_DIR}/cmake/PloutusAdapter.cmake)

ploutus_add_adapter_static(
    NAME amqp_svr
    SRCS
        utils.cpp
        channel_t.cpp
        md_exchange_t.cpp
        md_server_t.cpp
        msg_t.cpp
    INCS ${CMAKE_CURRENT_SOURCE_DIR}
)

ploutus_link_rabbitmq(amqp_svr PUBLIC)
