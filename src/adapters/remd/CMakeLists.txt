include(${PLOUTUS_PROJECT_DIR}/cmake/PloutusAdapter.cmake)
set(REMDVER v1.0)

ploutus_adapter_module(
    NAME remd
    SRCS md_exchange_t.cpp
    INCS ${CMAKE_CURRENT_SOURCE_DIR}/${REMDVER}/include
    VENDOR_LIBS ${CMAKE_CURRENT_SOURCE_DIR}/${REMDVER}/lib/libremd_api.so
)
