include(${PLOUTUS_PROJECT_DIR}/cmake/PloutusAdapter.cmake)
set(OESVER v0.1)

ploutus_adapter_module(
    NAME oescap
    SRCS md_exchange_t.cpp
    INCS ${CMAKE_CURRENT_SOURCE_DIR}/${OESVER}/include
    VENDOR_LIBS ${CMAKE_CURRENT_SOURCE_DIR}/${OESVER}/lib/liboescap_api.so
)
