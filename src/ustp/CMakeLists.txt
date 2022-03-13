
set(USTP_VERSION v2.00-p01)
set(USTP_INCLUDE ${PROJECT_SOURCE_DIR}/${USTP_VERSION})
set(USTP_LIBRARY ${PROJECT_SOURCE_DIR}/${USTP_VERSION})

include_directories(${USTP_INCLUDE}/include /usr/local/include /usr/include)
link_directories(${USTP_LIBRARY}/lib /usr/local/lib usr/lib)

set(ustp_srcs	
	md_exchange_t.cpp 
	td_exchange_t.cpp
	)

add_library(ustp ${ustp_srcs})
target_link_libraries(ustp USTPmduserapi)
target_link_libraries(ustp USTPtraderapi)
