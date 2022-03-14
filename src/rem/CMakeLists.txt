
set(REM_VERSION v2.0.3.51)
set(PROJECT_NAME ${CMAKE_CURRENT_SOURCE_DIR}/${REM_VERSION})
set(REM_INCLUDE  ${PROJECT_NAME}/include)
set(REM_LIBRARY  ${PROJECT_NAME}/lib)

include_directories(${REM_INCLUDE} /usr/local/include /usr/include)
link_directories(${REM_LIBRARY} /usr/local/lib usr/lib)

set(rem_srcs	
	md_exchange_t.cpp 
	td_exchange_t.cpp
	)

add_library(rem ${rem_srcs})
target_link_libraries(rem ploutus)
target_link_libraries(rem EESQuoteApi)
target_link_libraries(rem EESTraderApi)

file(COPY ${REM_LIBRARY}/libEESQuoteApi.so  DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
file(COPY ${REM_LIBRARY}/libEESTraderApi.so DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
