include(${PLOUTUS_PROJECT_DIR}/cmake/PloutusAdapter.cmake)
set(GXMDVER v0.1)

ploutus_adapter_module(
    NAME gxmd
    SRCS md_exchange_t.cpp
    INCS ${CMAKE_CURRENT_SOURCE_DIR}/${GXMDVER}/include
    VENDOR_LIBS ${CMAKE_CURRENT_SOURCE_DIR}/${GXMDVER}/lib/libgxmd_api.so
)
