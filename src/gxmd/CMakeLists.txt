
set(GXMD_VERSION v0.1)
set(PROJECT_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${GXMD_VERSION})
set(GXMD_INCLUDE ${PROJECT_NAME}/include)
set(GXMD_LIBRARY ${PROJECT_NAME}/lib)

include_directories(${GXMD_INCLUDE} /usr/local/include /usr/include)
link_directories(${GXMD_LIBRARY} /usr/local/lib usr/lib)

set(gxmd_srcs	
	md_exchange_t.cpp 
	)

add_library(gxmd ${gxmd_srcs})
target_link_libraries(gxmd gxmd_api)

file(COPY ${GXMD_LIBRARY}/libgxmd_api.so  DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
