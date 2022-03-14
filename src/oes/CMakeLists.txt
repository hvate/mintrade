
set(OES_VERSION v0.15.5.4-20180222)
set(PROJECT_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${OES_VERSION})
set(OES_INCLUDE  ${PROJECT_NAME}/include)
set(OES_LIBRARY  ${PROJECT_NAME}/lib)

include_directories(${OES_INCLUDE} /usr/local/include /usr/include)
link_directories(${OES_LIBRARY} /usr/local/lib usr/lib)

set(oes_srcs	
	md_exchange_t.cpp 
	)

add_library(oes ${oes_srcs})
target_link_libraries(oes oes_api)

file(COPY ${OES_LIBRARY}/liboes_api.so DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
