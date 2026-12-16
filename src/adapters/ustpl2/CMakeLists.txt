include(${PLOUTUS_PROJECT_DIR}/cmake/PloutusAdapter.cmake)
set(USTPL2VER v0.1)

ploutus_adapter_module(
    NAME ustpl2
    SRCS md_exchange_t.cpp
    INCS ${CMAKE_CURRENT_SOURCE_DIR}/${USTPL2VER}/include
    VENDOR_LIBS ${CMAKE_CURRENT_SOURCE_DIR}/${USTPL2VER}/lib/libustpl2_api.so
)
