
set(HTJS_VERSION v2.0)
set(PROJECT_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${HTJS_VERSION})
set(HTJS_INCLUDE ${PROJECT_NAME}/include)
set(HTJS_LIBRARY ${PROJECT_NAME}/lib)

include_directories(${HTJS_INCLUDE} /usr/local/include /usr/include)
link_directories(${HTJS_LIBRARY} /usr/local/lib usr/lib)

set(htjs_srcs	
	md_exchange_t.cpp 
	)

add_library(htjs ${htjs_srcs})
target_link_libraries(htjs HTmduserSHFE)

file(COPY ${HTJS_LIBRARY}/libHTmduserSHFE.so DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
