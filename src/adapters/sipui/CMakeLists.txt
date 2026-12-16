include(${PLOUTUS_PROJECT_DIR}/cmake/PloutusAdapter.cmake)
set(SIPUIVER sipui_20190118)

ploutus_adapter_module(
    NAME sipui
    SRCS md_exchange_t.cpp
    INCS ${CMAKE_CURRENT_SOURCE_DIR}/${SIPUIVER}/include
    VENDOR_LIBS ${CMAKE_CURRENT_SOURCE_DIR}/${SIPUIVER}/lib/libsipui2x64.so
)

# Vendor SIPUI headers use flexible/zero-length arrays (not ISO C++).
target_compile_options(sipui PRIVATE -Wno-pedantic)
