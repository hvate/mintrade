
set(XTP_VERSION v1.1.12.7)
set(PROJECT_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${XTP_VERSION})
set(XTP_INCLUDE ${PROJECT_NAME}/include)
set(XTP_LIBRARY ${PROJECT_NAME}/lib)

include_directories(${XTP_INCLUDE} /usr/local/include /usr/include)
link_directories(${XTP_LIBRARY} /usr/local/lib usr/lib)

set(xtp_srcs	
	md_exchange_t.cpp 
	td_exchange_t.cpp
	)

add_library(xtp ${xtp_srcs})
target_link_libraries(xtp ploutus)
target_link_libraries(xtp xtpquoteapiD)
target_link_libraries(xtp xtptraderapiD)


file(COPY ${XTP_LIBRARY}/libxtpquoteapiD.so  DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
file(COPY ${XTP_LIBRARY}/libxtptraderapiD.so DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
