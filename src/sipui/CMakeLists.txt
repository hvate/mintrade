
set(SIPUI_VERSION sipui_20190118)
set(PROJECT_NAME  ${CMAKE_CURRENT_SOURCE_DIR}/${SIPUI_VERSION})
set(SIPUI_INCLUDE ${PROJECT_NAME}/include)
set(SIPUI_LIBRARY ${PROJECT_NAME}/lib)

include_directories(${SIPUI_INCLUDE} /usr/local/include /usr/include)
link_directories(${SIPUI_LIBRARY} /usr/local/lib usr/lib)

set(sipui_srcs	
	md_exchange_t.cpp 
	)

add_library(sipui ${sipui_srcs})
target_link_libraries(sipui sipui2x64)

file(COPY ${SIPUI_LIBRARY}/libsipui2x64.so  DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
