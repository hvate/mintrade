include(${PLOUTUS_PROJECT_DIR}/cmake/PloutusAdapter.cmake)
set(GXL2VER v0.1)

ploutus_adapter_module(
    NAME gxl2p
    SRCS md_exchange_t.cpp
    INCS ${CMAKE_CURRENT_SOURCE_DIR}/${GXL2VER}/include
    VENDOR_LIBS ${CMAKE_CURRENT_SOURCE_DIR}/${GXL2VER}/lib/libcffexl2_api.so
)
