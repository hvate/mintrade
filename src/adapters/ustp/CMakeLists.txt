include(${PLOUTUS_PROJECT_DIR}/cmake/PloutusAdapter.cmake)
set(USTPVER v2.00-P01)

ploutus_adapter_module(
    NAME ustp
    SRCS md_exchange_t.cpp td_exchange_t.cpp
    INCS ${CMAKE_CURRENT_SOURCE_DIR}/${USTPVER}/include
    VENDOR_LIBS
        ${CMAKE_CURRENT_SOURCE_DIR}/${USTPVER}/lib/libUSTPmduserapi.so
        ${CMAKE_CURRENT_SOURCE_DIR}/${USTPVER}/lib/libUSTPtraderapi.so
)
