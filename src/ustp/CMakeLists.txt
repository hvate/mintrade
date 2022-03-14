
set(USTP_VERSION v2.00-P01)
set(PROJECT_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${USTP_VERSION})
set(USTP_INCLUDE ${PROJECT_NAME}/include)
set(USTP_LIBRARY ${PROJECT_NAME}/lib)

include_directories(${USTP_INCLUDE} /usr/local/include /usr/include)
link_directories(${USTP_LIBRARY} /usr/local/lib usr/lib)

set(ustp_srcs	
	md_exchange_t.cpp 
	td_exchange_t.cpp
	)

add_library(ustp ${ustp_srcs})
target_link_libraries(ustp USTPmduserapi)
target_link_libraries(ustp USTPtraderapi)

file(COPY ${USTP_LIBRARY}/libUSTPmduserapi.so DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
file(COPY ${USTP_LIBRARY}/libUSTPtraderapi.so DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
