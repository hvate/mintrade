
cmake_minimum_required(VERSION 3.10)

set(PLOUTUS_VERSION 0.1)
project(ploutus VERSION ${PLOUTUS_VERSION} LANGUAGES CXX)

message(STATUS "ploutus version:${PLOUTUS_VERSION}")

# ----------------------------------------------------------------------------------------
# Set default build to release
# ----------------------------------------------------------------------------------------
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Choose Release or Debug" FORCE)
endif()


# ----------------------------------------------------------------------------------------
# Compiler config
# ----------------------------------------------------------------------------------------
if(NOT CMAKE_CXX_STANDARD)
	set(CMAKE_CXX_STANDARD 17)
	set(CMAKE_CXX_STANDARD_REQUIRED ON)
endif()

set(CMAKE_CXX_EXENSIONS ON)


# ----------------------------------------------------------------------------------------
# Set PLOUTUS_MASTER_PROJECT to ON if we are building ploutus
# ----------------------------------------------------------------------------------------
# Check id ploutus is being used directly or via add_subdirectory, but allow overriding
if(NOT DEFINED PLOUTUS_MASTER_PROJECT)
	if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
		set(PLOUTUS_MASTER_PROJECT ON)
	else()
		set(PLOUTUS_MASTER_PROJECT OFF)
	endif()
endif()

# build shared option
option(PLOUTUS_BUILD_SHARED "Build shared library" OFF)

message(STATUS "CMAKE_SYSTEM_NAME:${CMAKE_SYSTEM_NAME}")
message(STATUS "PROJECT_SOURCE_DIR:${PROJECT_SOURCE_DIR}")

set(LIBRARY_OUTPUT_PATH ${PROJECT_BINARY_DIR}/lib)
set(EXECUTABLE_OUTPUT_PATH ${PROJECT_BINARY_DIR}/bin)
file(MAKE_DIRECTORY ${PROJECT_BINARY_DIR}/publish/ploutus)
file(MAKE_DIRECTORY ${PROJECT_BINARY_DIR}/publish/ploutus/protobuf)
file(MAKE_DIRECTORY ${PROJECT_BINARY_DIR}/publish/ploutus/strategy)

execute_process(COMMAND git show-ref --head --hash=7 | head -n 
    OUTPUT_VARIABLE GIT_VERSION 
    OUTPUT_STRIP_TRAILING_WHITESPACE 
    ERROR_QUIET
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
)
set(GIT_VERSION "VERSION = '3.7.0a0.fc3756c'")
message(STATUS "GIT_VERSION: ${GIT_VERSION}")
file(WRITE ${PROJECT_BINARY_DIR}/publish/ploutus/ver.py ${GIT_VERSION})

include_directories(${PROJECT_SOURCE_DIR})
include_directories(${PROJECT_SOURCE_DIR}/include /usr/local/include /usr/include)
link_directories(${PROJECT_SOURCE_DIR}/lib /usr/local/lib usr/lib)
include_directories(${PROJECT_SOURCE_DIR}/include/gtest)
link_directories(${PROJECT_SOURCE_DIR}/lib/gtest)


add_subdirectory(src/amqp)
add_subdirectory(src/ctp)
add_subdirectory(src/dcel2)
add_subdirectory(src/dfitc)
add_subdirectory(src/gva)
add_subdirectory(src/gxmd)
add_subdirectory(src/htjs)
add_subdirectory(src/hxmd)
#add_subdirectory(src/lts)
#add_subdirectory(src/lts_l2)
add_subdirectory(src/ma)
add_subdirectory(src/oes)
add_subdirectory(src/oescap)
add_subdirectory(src/ploutus)
add_subdirectory(src/python)
add_subdirectory(src/rem)
add_subdirectory(src/remd)
add_subdirectory(src/sipui)
#add_subdirectory(src/ut)
add_subdirectory(src/ustp)
#add_subdirectory(src/ustpl2)
#add_subdirectory(src/wind)
#add_subdirectory(src/wind_high)
add_subdirectory(src/xtp)
add_subdirectory(src/zmq)
#add_subdirectory(src/example)
