include(${PLOUTUS_PROJECT_DIR}/cmake/PloutusAdapter.cmake)
set(DFITCVER v1.4.1.5)
set(X1FITCVER x1v1.5.0.11)
set(L2FITCVER l2v1.1.5.1)

ploutus_adapter_module(
    NAME dfitc
    SRCS md_exchange_t.cpp l2md_exchange_t.cpp x1td_exchange_t.cpp
    INCS
        ${CMAKE_CURRENT_SOURCE_DIR}/${L2FITCVER}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/${DFITCVER}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/${X1FITCVER}/include
    VENDOR_LIBS
        ${CMAKE_CURRENT_SOURCE_DIR}/${DFITCVER}/lib/libDFITCMdApi_EN.so
        ${CMAKE_CURRENT_SOURCE_DIR}/${DFITCVER}/lib/libDFITCTraderApi_EN.so
        ${CMAKE_CURRENT_SOURCE_DIR}/${X1FITCVER}/lib/libx1_dfitc_api.so
        ${CMAKE_CURRENT_SOURCE_DIR}/${L2FITCVER}/lib/liblevel2Api.so
)
