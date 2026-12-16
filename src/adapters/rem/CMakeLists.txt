include(${PLOUTUS_PROJECT_DIR}/cmake/PloutusAdapter.cmake)
set(REMVER v2.0.3.51)

ploutus_adapter_module(
    NAME rem
    SRCS td_exchange_t.cpp md_exchange_t.cpp
    INCS ${CMAKE_CURRENT_SOURCE_DIR}/${REMVER}/include
    VENDOR_LIBS
        ${CMAKE_CURRENT_SOURCE_DIR}/${REMVER}/lib/libEESQuoteApi.so
        ${CMAKE_CURRENT_SOURCE_DIR}/${REMVER}/lib/libEESTraderApi.so
)
