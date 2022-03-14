
set(REMD_VERSION v1.0)
set(PROJECT_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${REMD_VERSION})
set(REMD_INCLUDE ${PROJECT_NAME}/include)
set(REMD_LIBRARY ${PROJECT_NAME}/lib)

include_directories(${REMD_INCLUDE} /usr/local/include /usr/include)
link_directories(${REMD_LIBRARY} /usr/local/lib usr/lib)

set(remd_srcs	
	md_exchange_t.cpp 
	)

add_library(remd ${remd_srcs})
target_link_libraries(remd bremd_api)

file(COPY ${REMD_LIBRARY}/libremd_api.so  DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
