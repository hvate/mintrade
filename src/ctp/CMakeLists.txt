
set(CTP_VERSION v6.3.15)
set(PROJECT_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${CTP_VERSION})
set(CTP_INCLUDE  ${PROJECT_NAME}/include)
set(CTP_LIBRARY  ${PROJECT_NAME}/lib)

include_directories(${CTP_INCLUDE} /usr/local/include /usr/include)
link_directories(${CTP_LIBRARY} /usr/local/lib /usr/lib)

set(ctp_srcs	
	md_exchange_t.cpp 
	td_exchange_t.cpp
	)

add_library(ctp ${ctp_srcs})
target_link_libraries(ctp LinuxDataCollect.so)
target_link_libraries(ctp thostmduserapi_se.so)
target_link_libraries(ctp thosttraderapi_se.so)

file(COPY ${CTP_LIBRARY}/LinuxDataCollect.so  DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
file(COPY ${CTP_LIBRARY}/thosttraderapi_se.so DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
file(COPY ${CTP_LIBRARY}/thostmduserapi_se.so DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
