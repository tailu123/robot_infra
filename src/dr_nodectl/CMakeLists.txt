cmake_minimum_required(VERSION 3.10)
project(dr_nodectl)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    include(config.cmake)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra")
set(CMAKE_BUILD_TYPE Release)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(drdds REQUIRED)
find_package(yaml-cpp REQUIRED)

set(BUILD_CODE_GEN OFF CACHE BOOL "" FORCE)
set(BUILD_DOC OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_LIBSYSTEMD OFF CACHE BOOL "" FORCE)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(DR_NODECTL_INSTALL_BASE "${CMAKE_INSTALL_PREFIX}")
else()
    set(DR_NODECTL_INSTALL_BASE "${CMAKE_INSTALL_PREFIX}/dr_nodectl")
endif()

set(DR_NODECTL_SERVICE_EXECUTABLE "${CPACK_PACKAGING_INSTALL_PREFIX}/bin/dr_nodectl")
set(DR_NODECTL_SERVICE_CONFIG "/var/opt/robot/conf/dr_nodectl/dr_nodectl.yaml")
set(DR_NODECTL_SERVICE_SCRIPT "${CPACK_PACKAGING_INSTALL_PREFIX}/scripts/dr_nodectl_run.sh")
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/systemd/dr_nodectl.service.in
    ${CMAKE_CURRENT_BINARY_DIR}/dr_nodectl.service
    @ONLY
)

include_directories(
    ${PROJECT_SOURCE_DIR}/include
    ${drdds_INCLUDE_DIRS}
    /usr/local/include
)

file(GLOB_RECURSE SOURCES
    "src/common/*.cpp"
    "src/systemd/*.cpp"
    "src/core/*.cpp"
    "src/dds/*.cpp"
    "src/nodectl.cpp"
)

add_executable(dr_nodectl ${SOURCES} src/main.cpp)

set_target_properties(dr_nodectl PROPERTIES
    BUILD_RPATH "/usr/local/lib;/usr/local/lib/aarch64-linux-gnu"
    INSTALL_RPATH "/usr/local/lib;/usr/local/lib/aarch64-linux-gnu"
)

target_link_libraries(dr_nodectl
    ${drdds_LIBRARIES}
    yaml-cpp
    log4cplus
    pthread
)

install(TARGETS dr_nodectl
        RUNTIME DESTINATION ${CPACK_PACKAGING_INSTALL_PREFIX}/bin)

install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/config/
        DESTINATION ${DR_NODECTL_INSTALL_BASE}/conf
        FILES_MATCHING PATTERN "*.yaml")

install(FILES ${CMAKE_CURRENT_BINARY_DIR}/dr_nodectl.service
        DESTINATION ${DR_NODECTL_INSTALL_BASE}/systemd)

install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/polkit/50-dr-nodectl.rules
              ${CMAKE_CURRENT_SOURCE_DIR}/polkit/50-dr-nodectl.pkla
        DESTINATION ${DR_NODECTL_INSTALL_BASE}/polkit)

install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/change_log.md
        DESTINATION ${DR_NODECTL_INSTALL_BASE})

message(STATUS "")
message(STATUS "========================================")
message(STATUS "dr_nodectl Build Configuration:")
message(STATUS "  Version: ${CPACK_PACKAGE_VERSION}")
message(STATUS "  Git Branch: ${CURRENT_GIT_BRANCH}")
message(STATUS "  Git Hash: ${GIT_COMMIT_SHORT}")
message(STATUS "  Build Time: ${CURRENT_TIME}")
message(STATUS "  C++ Standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "  Build Type: ${CMAKE_BUILD_TYPE}")
message(STATUS "  Install Prefix: ${CMAKE_INSTALL_PREFIX}")
message(STATUS "  Architecture: ${CPACK_DEBIAN_PACKAGE_ARCHITECTURE}")
message(STATUS "========================================")
message(STATUS "")

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    include(CPack)
endif()
