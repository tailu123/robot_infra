/**
 * @file fault_detector_memory.hpp
 * @brief 内存故障检测器
 */

#ifndef FAULT_DETECTOR_MEMORY_HPP
#define FAULT_DETECTOR_MEMORY_HPP

#include <map>
#include <memory>
#include <string>

#include "dem/level_monitor.hpp"
#include "drdds/core/common_type.h"
#include "fault_detector.hpp"

/**
 * @brief 内存故障检测器
 * @details 检测内存相关的故障：使用率、温度等，使用多级阈值监控
 */
class FaultDetectorMemory : public FaultDetector {
 public:
  using FaultEvent = drdds::msg::FaultEvent;
  using MemoryStatus = drdds::msg::MemoryStatus;

  FaultDetectorMemory();
  ~FaultDetectorMemory() override = default;

  /**
   * @brief 配置检测器
   * @param config YAML配置节点
   * @param topic_name 组件名称
   */
  void configure(const std::vector<FaultCfgItem>& config, const std::string& topic_name) override;

  /**
   * @brief 执行内存故障检测
   * @param msg 原始数据消息指针 (MemoryStatus)
   * @return 检测到的故障事件列表
   */
  std::vector<FaultEvent> detect(const std::shared_ptr<void>& msg) override;

 private:
  // 每个resource_id的上次数据, 用于判断数据是否变化
  std::map<std::string, std::shared_ptr<MemoryStatus>> last_data_map_;

  // 多级阈值监控器映射: key = resource_id + ":" + name
  std::map<std::string, LevelMonitor<uint32_t>> monitors_;
};

#endif  // FAULT_DETECTOR_MEMORY_HPP
