cmake_minimum_required(VERSION 3.10)
cmake_policy(SET CMP0048 NEW)

# 支持交叉编译
option(CROSS_COMPILE "Enable aarch64 cross compilation" OFF)
if(CROSS_COMPILE)
    SET(CMAKE_SYSTEM_NAME Linux)
    SET(CMAKE_SYSTEM_PROCESSOR aarch64)
    SET(CMAKE_C_COMPILER "aarch64-linux-gnu-gcc")
    SET(CMAKE_CXX_COMPILER "aarch64-linux-gnu-g++")
    SET(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
    SET(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
    SET(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
endif()

project(robot_infra LANGUAGES CXX)

include(config.cmake)

if(CMAKE_BUILD_TYPE STREQUAL "")
    set(CMAKE_BUILD_TYPE Release)
    add_definitions(-O3)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall)

set(EXECUTABLE_OUTPUT_PATH ${PROJECT_BINARY_DIR}/bin)

if(BUILD_TESTING)
  enable_testing()
endif()

add_subdirectory(src/dr_nodectl)
add_subdirectory(src/dr_system_monitor)

install(DIRECTORY ./conf DESTINATION ${CMAKE_INSTALL_PREFIX})
install(DIRECTORY ./scripts DESTINATION ${CMAKE_INSTALL_PREFIX})
install(FILES ./change_log.md DESTINATION ${CMAKE_INSTALL_PREFIX})

include(CPack)
