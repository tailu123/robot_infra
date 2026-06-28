/**
 * @file fault_detector_cpu.hpp
 * @brief CPU故障检测器
 */

#ifndef FAULT_DETECTOR_CPU_HPP
#define FAULT_DETECTOR_CPU_HPP

#include <map>
#include <string>

#include "dem/level_monitor.hpp"
#include "drdds/core/common_type.h"
#include "fault_detector.hpp"

/**
 * @brief CPU故障检测器
 * @details 检测CPU相关的故障：温度, 使用率等
 */
class FaultDetectorCPU : public FaultDetector {
 public:
  using FaultEvent = drdds::msg::FaultEvent;
  using CPUStatus = drdds::msg::CPUStatus;

 public:
  FaultDetectorCPU();
  ~FaultDetectorCPU() override = default;

  /**
   * @brief 配置检测器
   * @param config YAML配置节点
   * @param topic_name 组件名称
   */
  void configure(const std::vector<FaultCfgItem>& config, const std::string& topic_name) override;

  /**
   * @brief 执行CPU故障检测
   * @param msg 原始数据消息指针 (CPUStatus)
   * @return 检测到的故障事件列表
   */
  std::vector<FaultEvent> detect(const std::shared_ptr<void>& msg) override;

 private:
  /**
   * @brief 比较两个CPUStatus消息的数据是否相同（不比较时间戳）
   * @param last_data 上次数据
   * @param cpu_data 当前数据
   * @return true 数据相同, false 数据不同
   */
  bool isDataSame(const std::shared_ptr<CPUStatus>& last_data, const std::shared_ptr<CPUStatus>& cpu_data) const;

  /**
   * @brief 计算CPU频率使用率百分比（最小值）
   * @param cpu_data CPU状态数据
   * @return 频率使用率百分比 [0-100]
   */
  uint32_t calculateMinFrequencyRatio(const std::shared_ptr<CPUStatus>& cpu_data) const;

 private:
  // 每个resource_id的上次数据, 用于判断数据是否变化
  std::map<std::string, std::shared_ptr<CPUStatus>> last_data_map_;
  // 多级阈值监控器：key = resource_id:name
  std::map<std::string, LevelMonitor<uint32_t>> monitors_;
};

#endif  // FAULT_DETECTOR_CPU_HPP