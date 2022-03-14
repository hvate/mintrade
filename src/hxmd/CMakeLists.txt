
set(HXMD_VERSION v0.2)
set(PROJECT_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${HXMD_VERSION})
set(HXMD_INCLUDE ${PROJECT_NAME}/include)
set(HXMD_LIBRARY ${PROJECT_NAME}/lib)

include_directories(${HXMD_INCLUDE} /usr/local/include /usr/include)
link_directories(${HXMD_LIBRARY} /usr/local/lib usr/lib)

set(hxmd_srcs	
	md_exchange_t.cpp 
	)

add_library(hxmd ${hxmd_srcs})
target_link_libraries(hxmd hxmd_api)

file(COPY ${HXMD_LIBRARY}/libhxmd_api.so DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
