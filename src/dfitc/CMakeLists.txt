
set(DFITC_VERSION  v1.4.1.5)
set(X1FITC_VERSION x1v1.5.0.11)
set(L2FITC_VERSION l2v1.1.5.1)

set(DFITC_NAME  ${CMAKE_CURRENT_SOURCE_DIR}/${DFITC__VERSION})
set(L2FITC_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${DFITC__VERSION})
set(X1FITC_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${X1FITC_VERSION})

include_directories(${DFITC_NAME}/include /usr/local/include /usr/include)
include_directories(${L2FITC_NAME}/include)
include_directories(${X1FITC_NAME}/include)

link_directories(${DFITC_NAME}/lib /usr/local/lib usr/lib)
link_directories(${L2FITC_NAME}/lib)
link_directories(${X1FITC_NAME}/lib)

set(dfitc_srcs	
	md_exchange_t.cpp 
	l2md_exchange_t.cpp
	x1td_exchange_t.cpp
	)

add_library(dfitc ${dfitc_srcs})
target_link_libraries(dfitc level2Api)
target_link_libraries(dfitc x1_dfitc_api)
target_link_libraries(dfitc DFITCMdApi_EN)
target_link_libraries(dfitc DFITCTraderApi_EN)
