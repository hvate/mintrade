
set(GVA_VERSION v2014.08.27)
set(PROJECT_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${GVA_VERSION})
set(GVA_INCLUDE  ${PROJECT_NAME}/include)
set(GVA_LIBRARY  ${PROJECT_NAME}/lib)

include_directories(${GVA_INCLUDE} /usr/local/include /usr/include)
link_directories(${GVA_LIBRARY} /usr/local/lib usr/lib)

set(gva_srcs	
	md_exchange_t.cpp 
	)

add_library(gva ${gva_srcs})
#target_link_libraries(gva gva_api)

#file(COPY ${GVA_LIBRARY}/libgva_api.so  DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
