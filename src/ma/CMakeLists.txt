
set(MA_VERSION v2.6)
set(PROJECT_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${MA_VERSION})
set(MA_INCLUDE   ${PROJECT_NAME}/include)
set(MA_LIBRARY   ${PROJECT_NAME}/lib)

include_directories(${MA_INCLUDE} /usr/local/include /usr/include)
link_directories(${MA_LIBRARY} /usr/local/lib usr/lib)

set(ma_srcs	
	md_exchange_t.cpp 
	)

add_library(ma ${ma_srcs})
target_link_libraries(ma xsdk)
target_link_libraries(ma Objects)
target_link_libraries(ma encrypt)
target_link_libraries(ma maCliApi)
target_link_libraries(ma maMktData)
target_link_libraries(ma maTradeApi)

file(COPY ${MA_LIBRARY}/libxsdk.so       DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
file(COPY ${MA_LIBRARY}/libObjects.so    DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
file(COPY ${MA_LIBRARY}/libencrypt.so    DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
file(COPY ${MA_LIBRARY}/libmaCliApi.so   DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
file(COPY ${MA_LIBRARY}/libmaMktData.so  DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
file(COPY ${MA_LIBRARY}/libmaTradeApi.so DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
