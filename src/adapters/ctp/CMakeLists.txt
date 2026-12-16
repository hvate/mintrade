include(${PLOUTUS_PROJECT_DIR}/cmake/PloutusAdapter.cmake)

set(CTPVER v6.3.15)

# thost*.so ship without lib prefix; ensure libthost*.so symlinks exist for linkers
foreach(_ctp_so thostmduserapi_se.so thosttraderapi_se.so)
    set(_ctp_lib "${CMAKE_CURRENT_SOURCE_DIR}/${CTPVER}/lib/${_ctp_so}")
    ploutus_resolve_vendor_link_path("${_ctp_lib}" _ctp_link)
endforeach()

ploutus_adapter_module(
    NAME ctp
    SRCS md_exchange_t.cpp td_exchange_t.cpp
    INCS ${CMAKE_CURRENT_SOURCE_DIR}/${CTPVER}/include
    VENDOR_LIBS
        ${CMAKE_CURRENT_SOURCE_DIR}/${CTPVER}/lib/thostmduserapi_se.so
        ${CMAKE_CURRENT_SOURCE_DIR}/${CTPVER}/lib/thosttraderapi_se.so
        ${CMAKE_CURRENT_SOURCE_DIR}/${CTPVER}/lib/LinuxDataCollect.so
)
