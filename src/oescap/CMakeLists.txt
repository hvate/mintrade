
set(OESCAP_VERSION v0.1)
set(PROJECT_NAME   ${CMAKE_CURRENT_SOURCE_DIR}/${OESCAP_VERSION})
set(OESCAP_INCLUDE ${PROJECT_NAME}/include)
set(OESCAP_LIBRARY ${PROJECT_NAME}/lib)

include_directories(${OESCAP_INCLUDE} /usr/local/include /usr/include)
link_directories(${OESCAP_LIBRARY} /usr/local/lib usr/lib)

set(oescap_srcs	
	md_exchange_t.cpp 
	)

add_library(oescap ${oescap_srcs})
target_link_libraries(oescap oescap_api)

file(COPY ${OESCAP_LIBRARY}/liboescap_api.so DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
