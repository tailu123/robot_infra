# System Monitor Test Suite CMakeLists.txt
# 包含系统监控模块的所有单元测试
# 注意：此文件仅在 BUILD_TESTING=ON 时被主 CMakeLists.txt 引用
# drdds 依赖已在父 CMakeLists.txt 中通过 REQUIRED 强制要求，变量会自动继承

# 获取所有测试源文件
file(GLOB FAULT_CENTER_TEST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/test_*.cpp")

# 输出找到的测试文件信息
message(STATUS "Found system monitor tests:")
foreach(test_file ${FAULT_CENTER_TEST_SOURCES})
  get_filename_component(test_name ${test_file} NAME_WE)
  message(STATUS "  - ${test_name}")
endforeach()

# 查找 GTest
find_package(GTest REQUIRED)
include(GoogleTest)

# 定义源码路径
set(SYSTEM_STATUS_SRC_DIR ${PROJECT_SOURCE_DIR})
set(SYSTEM_MONITOR_SRC_DIR ${PROJECT_SOURCE_DIR}/src)

# 输出构建信息
message(STATUS "Building in TEST mode (BUILD_TESTING=ON)")
message(STATUS "Main program (system_status_node) will NOT be built in test mode")

# 为每个测试文件创建可执行文件
add_custom_target(system_monitor_tests)

foreach(test_source ${FAULT_CENTER_TEST_SOURCES})
  get_filename_component(test_name ${test_source} NAME_WE)
  
  # 根据测试名称，指定对应的实现源文件
  set(test_impl_sources "")
  
  if(test_name STREQUAL "test_fault_detector_cpu")
    list(APPEND test_impl_sources
      ${SYSTEM_MONITOR_SRC_DIR}/detector/fault_detector_cpu.cpp
      ${SYSTEM_MONITOR_SRC_DIR}/detector/fault_detector.cpp
    )
  elseif(test_name STREQUAL "test_fault_detector_memory")
    list(APPEND test_impl_sources
      ${SYSTEM_MONITOR_SRC_DIR}/detector/fault_detector_memory.cpp
      ${SYSTEM_MONITOR_SRC_DIR}/detector/fault_detector.cpp
    )

  elseif(test_name STREQUAL "test_fault_detector_network")
    list(APPEND test_impl_sources
      ${SYSTEM_MONITOR_SRC_DIR}/detector/fault_detector_network.cpp
      ${SYSTEM_MONITOR_SRC_DIR}/detector/fault_detector.cpp
    )
  elseif(test_name STREQUAL "test_fault_detector_filesystem")
    list(APPEND test_impl_sources
      ${SYSTEM_MONITOR_SRC_DIR}/detector/fault_detector_filesystem.cpp
      ${SYSTEM_MONITOR_SRC_DIR}/detector/fault_detector.cpp
      )
  elseif(test_name STREQUAL "test_fault_detector_manager")
  list(APPEND test_impl_sources
    ${SYSTEM_MONITOR_SRC_DIR}/detector/fault_detector_manager.cpp
    ${SYSTEM_MONITOR_SRC_DIR}/detector/fault_detector.cpp
    ${SYSTEM_MONITOR_SRC_DIR}/detector/fault_detector_cpu.cpp
    ${SYSTEM_MONITOR_SRC_DIR}/detector/fault_detector_memory.cpp
    ${SYSTEM_MONITOR_SRC_DIR}/detector/fault_detector_network.cpp
    ${SYSTEM_MONITOR_SRC_DIR}/detector/fault_detector_filesystem.cpp
  )
  elseif(test_name STREQUAL "test_system_status_printer")
    # SystemStatusPrinter 测试 - 仅需要 printer 源文件
    list(APPEND test_impl_sources
      ${SYSTEM_MONITOR_SRC_DIR}/printer/system_status_printer.cpp
    )

  elseif(test_name STREQUAL "test_process_status_collector")
    # ProcessStatusCollector 重构测试 - 需要 collector 源文件
    list(APPEND test_impl_sources
      ${SYSTEM_MONITOR_SRC_DIR}/collector/process_status_collector.cpp
    )

  elseif(test_name STREQUAL "test_level_monitor")
    # LevelMonitor 是 header-only 模板类，无需额外实现源文件

  endif()
  
  # 创建测试可执行文件
  add_executable(${test_name} ${test_source} ${test_impl_sources})
  add_dependencies(system_monitor_tests ${test_name})
  
  # 设置 C++17 标准
  target_compile_features(${test_name} PUBLIC cxx_std_17)
  
  # 在单元测试环境下，使用 printf 替代 log4cplus
  target_compile_definitions(${test_name} PRIVATE BUILD_TESTING)
  
  # 设置包含目录 - 需要包含正确的路径以便找到 detector/...
  # 使用 PROJECT_SOURCE_DIR 指向 system_status_node 目录
  target_include_directories(${test_name} PRIVATE
    ${PROJECT_SOURCE_DIR}/include
    ${PROJECT_SOURCE_DIR}/src
    ${SYSTEM_MONITOR_SRC_DIR}
    ${SYSTEM_MONITOR_SRC_DIR}/detector
    ${SYSTEM_MONITOR_SRC_DIR}/printer
    ${drdds_INCLUDE_DIRS}
    ${dem_INCLUDE_DIRS}
    ${GTEST_INCLUDE_DIRS}
  )
    
  # 添加库搜索路径
  # target_link_directories(${test_name} PRIVATE /usr/local/lib)
  
  # 链接必要的库
  target_link_libraries(${test_name}
    GTest::gtest
    GTest::gtest_main
    drdds
    ${drdds_LIBRARIES}
    dem::dem_client
    -llog4cplus
  )
  
  # 添加库搜索路径
  target_link_directories(${test_name} PRIVATE /usr/local/lib)
  
  # 设置 RPATH，让可执行文件在运行时能找到共享库
  set_target_properties(${test_name} PROPERTIES
    BUILD_RPATH "/usr/local/lib;/opt/fastcdr/lib"
    INSTALL_RPATH "/usr/local/lib;/opt/fastcdr/lib"
  )

  # 注册测试 - 使用 gtest_discover_tests 自动发现所有测试用例
  gtest_discover_tests(${test_name})
  
  message(STATUS "Registered test: ${test_name}")
endforeach()

# 汇总信息
list(LENGTH FAULT_CENTER_TEST_SOURCES test_count)
message(STATUS "Total system monitor tests: ${test_count}")
message(STATUS "To run all tests: ctest -V")
message(STATUS "To run all tests: ctest --output-on-failure")
message(STATUS "To run a specific test: ctest -V -R test_name")
