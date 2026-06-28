#pragma once

#include <string>
#include <vector>

#include "drdds/core/common_type.h"
#include "system_types.h"

class SystemStatusPrinter {
 public:
  using CPUStatus = drdds::msg::CPUStatus;
  using FileSystemStatus = drdds::msg::FileSystemStatus;
  using NetworkStatus = drdds::msg::NetworkStatus;
  using MemoryStatus = drdds::msg::MemoryStatus;
  using ProcessStatus = drdds::msg::ProcessStatus;

  // 返回格式化后的字符串向量：第一行为分隔符，第二行为标题，后续为数据行
  std::vector<std::string> format(const CPUStatus& msg) const;

  std::vector<std::string> format(const FileSystemStatus& msg) const;

  std::vector<std::string> format(const std::vector<FileSystemStatus>& msgs) const;

  std::vector<std::string> format(const NetworkStatus& msg) const;

  std::vector<std::string> format(const std::vector<NetworkStatus>& msgs) const;

  std::vector<std::string> format(const MemoryStatus& msg) const;

  std::vector<std::string> format(const ProcessStatus& msg) const;

  std::vector<std::string> format(const std::vector<ProcessStatus>& msgs) const;

  /**
   * @brief CPU报警时，按核心dump进程详情
   * @param cpu_msg 当前CPU状态消息（含每核利用率）
   * @param processes 进程快照数据
   * @return 格式化后的字符串向量
   */
  std::vector<std::string> dumpProcessesByCore(const CPUStatus& cpu_msg,
                                               const std::vector<ProcessInfo>& processes) const;

  /**
   * @brief 内存报警时，按RSS排序打印进程详情
   * @param processes 进程快照数据
   * @return 格式化后的字符串向量
   */
  std::vector<std::string> dumpProcessesByMemory(const std::vector<ProcessInfo>& processes) const;
};
