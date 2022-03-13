
set(REM_VERSION v2.0.3.51)
set(REM_INCLUDE ${PROJECT_SOURCE_DIR}/${REM_VERSION})
set(REM_LIBRARY ${PROJECT_SOURCE_DIR}/${REM_VERSION})

include_directories(${REM_INCLUDE}/include /usr/local/include /usr/include)
link_directories(${REM_LIBRARY}/lib /usr/local/lib usr/lib)

set(rem_srcs	
	md_exchange_t.cpp 
	td_exchange_t.cpp
	)

add_library(rem ${rem_srcs})
target_link_libraries(rem ploutus)
target_link_libraries(rem libEESQuoteApi)
target_link_libraries(rem libEESTraderApi)
