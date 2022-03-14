
set(DFITC_VERSION  v1.4.1.5)
set(L2FITC_VERSION l2v1.1.5.1)
set(X1FITC_VERSION x1v1.5.0.11)

set(DFITC_NAME  ${CMAKE_CURRENT_SOURCE_DIR}/${DFITC_VERSION})
set(L2FITC_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${L2FITC_VERSION})
set(X1FITC_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${X1FITC_VERSION})

set(DFITC_INCLUDE  ${DFITC_NAME}/include)
set(L2FITC_INCLUDE ${L2FITC_NAME}/include)
set(X1FITC_INCLUDE ${X1FITC_NAME}/include)

set(DFITC_LIBRARY  ${DFITC_NAME}/lib)
set(L2FITC_LIBRARY ${L2FITC_NAME}/lib)
set(X1FITC_LIBRARY ${X1FITC_NAME}/lib)

include_directories(${DFITC_INCLUDE}  /usr/local/include /usr/include)
include_directories(${L2FITC_INCLUDE} /usr/local/include /usr/include)
include_directories(${X1FITC_INCLUDE} /usr/local/include /usr/include)

link_directories(${DFITC_LIBRARY}  /usr/local/lib /usr/lib)
link_directories(${L2FITC_LIBRARY} /usr/local/lib /usr/lib)
link_directories(${X1FITC_LIBRARY} /usr/local/lib /usr/lib)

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

file(COPY ${DFITC_LIBRARY}/libDFITCMdApi_EN.so     DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
file(COPY ${DFITC_LIBRARY}/libDFITCTraderApi_EN.so DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
file(COPY ${L2FITC_LIBRARY}/liblevel2Api.so        DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
file(COPY ${X1FITC_LIBRARY}/libx1_dfitc_api.so     DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
