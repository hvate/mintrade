include(${PLOUTUS_PROJECT_DIR}/cmake/PloutusAdapter.cmake)
set(DCEL2VER v0.1)

ploutus_adapter_module(
    NAME dcel2
    SRCS md_exchange_t.cpp
    INCS ${CMAKE_CURRENT_SOURCE_DIR}/${DCEL2VER}/include
    VENDOR_LIBS ${CMAKE_CURRENT_SOURCE_DIR}/${DCEL2VER}/lib/libdcel2_api.so
)
