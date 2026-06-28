# 指定最低CMake版本
cmake_minimum_required(VERSION 3.10)

# 项目名称和语言
project(dr_system_monitor LANGUAGES CXX)

find_package(drdds REQUIRED)
find_package(dem REQUIRED)

file(GLOB DR_SYSTEM_MONITOR_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/collector/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/mapper/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/printer/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/publisher/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/detector/*.cpp"
)

add_executable(dr_system_monitor ${DR_SYSTEM_MONITOR_SOURCES})

target_compile_features(dr_system_monitor PUBLIC cxx_std_17)

set(DR_SYSTEM_MONITOR_INSTALL_BASE "${CMAKE_INSTALL_PREFIX}/dr_system_monitor")
set(DR_SYSTEM_MONITOR_SERVICE_EXECUTABLE "${CPACK_PACKAGING_INSTALL_PREFIX}/bin/dr_system_monitor")
set(DR_SYSTEM_MONITOR_SERVICE_SCRIPT "${CPACK_PACKAGING_INSTALL_PREFIX}/scripts/dr_system_monitor_run.sh")
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/systemd/dr_system_monitor.service.in
    ${CMAKE_CURRENT_BINARY_DIR}/dr_system_monitor.service
    @ONLY
)

target_include_directories(dr_system_monitor
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${drdds_INCLUDE_DIRS}
        ${dem_INCLUDE_DIRS}
        /usr/local/include
)

set_target_properties(dr_system_monitor PROPERTIES
    BUILD_RPATH "/usr/local/lib;/usr/local/lib/aarch64-linux-gnu"
    INSTALL_RPATH "/usr/local/lib;/usr/local/lib/aarch64-linux-gnu"
)

target_link_libraries(dr_system_monitor
    PUBLIC
        ${drdds_LIBRARIES}
        dem::dem_client
        log4cplus
        pthread
)

install(TARGETS dr_system_monitor
    RUNTIME DESTINATION ${CPACK_PACKAGING_INSTALL_PREFIX}/bin
)

install(FILES ${CMAKE_CURRENT_BINARY_DIR}/dr_system_monitor.service
    DESTINATION ${DR_SYSTEM_MONITOR_INSTALL_BASE}/systemd
)

if(BUILD_TESTING)
  find_package(GTest REQUIRED)
  enable_testing()
  add_subdirectory(test)
endif()
