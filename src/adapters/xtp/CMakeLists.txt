include(${PLOUTUS_PROJECT_DIR}/cmake/PloutusAdapter.cmake)
set(XTPVER v1.1.12.7)

ploutus_adapter_module(
    NAME xtp
    SRCS md_exchange_t.cpp td_exchange_t.cpp
    INCS ${CMAKE_CURRENT_SOURCE_DIR}/${XTPVER}/include
    VENDOR_LIBS
        ${CMAKE_CURRENT_SOURCE_DIR}/${XTPVER}/lib/libxtpquoteapiD.so
        ${CMAKE_CURRENT_SOURCE_DIR}/${XTPVER}/lib/libxtptraderapiD.so
)
