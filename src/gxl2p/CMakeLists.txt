
set(GXL2P_VERSION v0.1)
set(GXL2P_INCLUDE ${PROJECT_SOURCE_DIR}/${GXL2P_VERSION})
set(GXL2P_LIBRARY ${PROJECT_SOURCE_DIR}/${GXL2P_VERSION})

include_directories(${GXL2P_INCLUDE}/include /usr/local/include /usr/include)
link_directories(${GXL2P_LIBRARY}/lib /usr/local/lib usr/lib)

set(gxl2p_srcs	
	md_exchange_t.cpp 
	)

add_library(gxl2p ${gxl2p_srcs})
target_link_libraries(gxl2p cffexl2_api)
