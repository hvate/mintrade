
set(DCEL2_VERSION v0.1)
set(PROJECT_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${DCEL2_VERSION})
set(DCEL2_INCLUDE ${PROJECT_NAME}/include)
set(DCEL2_LIBRARY ${PROJECT_NAME}/lib)

include_directories(${DCEL2_INCLUDE} /usr/local/include /usr/include)
link_directories(${DCEL2_LIBRARY} /usr/local/lib /usr/lib)

set(dcel2_srcs	
	md_exchange_t.cpp 
	)

add_library(dcel2 ${dcel2_srcs})
target_link_libraries(dcel2 dcel2_api)

file(COPY ${DCEL2_LIBRARY}/libdcel2_api.so  DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
