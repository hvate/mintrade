
set(MA_VERSION v2.6)
set(PROJECT_NAME ${PROJECT_SOURCE_DIR}/${MA_VERSION})
set(MA_INCLUDE ${PROJECT_NAME}/include)
set(MA_LIBRARY ${PROJECT_NAME}/lib)

include_directories(${MA_INCLUDE} /usr/local/include /usr/include)
link_directories(${MA_LIBRARY} /usr/local/lib usr/lib)

set(ma_srcs	
	md_exchange_t.cpp 
	)

add_library(ma ${ma_srcs})
target_link_libraries(ma maCliApi)
target_link_libraries(ma maMktData)
target_link_libraries(ma maTradeApi)
target_link_libraries(ma xsdk)
target_link_libraries(ma Objects)
target_link_libraries(ma encrypt)
