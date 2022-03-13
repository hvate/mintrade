
set(python_srcs
	db.cpp 
	log.cpp 
	mkt.cpp 
	prc.cpp 
	conf.cpp 
	backtest.cpp 
	simulator.cpp 
	callback.cpp 
	order_handler.cpp
	)

add_library(c_mod SHARED ${python_srcs})

#target_link_libraries()
#file(GLOB SCRIPTS_FILES  "${CMAKE_CURRENT_SOURCE_DIR}/scripts/*.py")
#file(GLOB STRATEGY_FILES "${CMAKE_CURRENT_SOURCE_DIR}/scripts/strategy/*.py")
#file(COPY ${SCRIPTS_FILES}  DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus)
#file(COPY ${STRATEGY_FILES} DESTINATION ${PROJECT_BINARY_DIR}/publish/ploutus/strategy)
#file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/setup.py DESTINATION ${PROJECT_BINARY_DIR}/publish)
