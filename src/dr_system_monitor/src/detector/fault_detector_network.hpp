/**
 * @file fault_detector_network.hpp
 * @brief 网络故障检测器
 */

#ifndef FAULT_DETECTOR_NETWORK_HPP
#define FAULT_DETECTOR_NETWORK_HPP

#include <map>
#include <string>

#include "dem/level_monitor.hpp"
#include "drdds/core/common_type.h"
#include "fault_detector.hpp"

/**
 * @brief 网络故障检测器
 * @details 检测网络相关的故障：上传/下载速度等，使用多级阈值监控
 */
class FaultDetectorNetwork : public FaultDetector {
 public:
  using FaultEvent = drdds::msg::FaultEvent;
  using NetworkStatus = drdds::msg::NetworkStatus;

  FaultDetectorNetwork();
  ~FaultDetectorNetwork() override = default;

  /**
   * @brief 配置检测器
   * @param config YAML配置节点
   * @param topic_name 组件名称
   */
  void configure(const std::vector<FaultCfgItem>& config, const std::string& topic_name) override;

  /**
   * @brief 执行网络故障检测
   * @param msg 原始数据消息指针 (NetworkStatus)
   * @return 检测到的故障事件列表
   */
  std::vector<FaultEvent> detect(const std::shared_ptr<void>& msg) override;

 private:
  // 每个resource_id的上次数据, 用于判断数据是否变化
  std::map<std::string, std::shared_ptr<NetworkStatus>> last_data_map_;

  // 多级阈值监控器映射: key = resource_id + ":" + name
  std::map<std::string, LevelMonitor<uint32_t>> monitors_;

  // NET_LINK_DOWN 状态跟踪：key = resource_id, value = 上一次 is_up() 状态
  std::map<std::string, bool> link_states_;
};

#endif  // FAULT_DETECTOR_NETWORK_HPP
