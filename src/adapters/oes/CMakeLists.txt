include(${PLOUTUS_PROJECT_DIR}/cmake/PloutusAdapter.cmake)
set(MDSVER v0.15.5.4-20180222)

ploutus_adapter_module(
    NAME oes
    SRCS md_exchange_t.cpp
    INCS ${CMAKE_CURRENT_SOURCE_DIR}/${MDSVER}/include
    VENDOR_LIBS ${CMAKE_CURRENT_SOURCE_DIR}/${MDSVER}/lib/liboes_api.so
)
