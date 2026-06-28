/**
 * @file fault_detector_manager.hpp
 * @brief 故障检测器管理器
 * @details 统一管理所有故障检测器的创建, 配置和生命周期
 */

#ifndef FAULT_DETECTOR_MANAGER_HPP
#define FAULT_DETECTOR_MANAGER_HPP

#include <chrono>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "dem/common.hpp"
#include "drdds/core/common_type.h"
#include "fault_detector.hpp"

/**
 * @brief 故障检测器管理器
 * @details 统一管理所有故障检测器的创建, 配置和生命周期
 */
class FaultDetectorManager {
 public:
  using FaultEvent = drdds::msg::FaultEvent;
  FaultDetectorManager() = default;
  ~FaultDetectorManager() = default;

  /**
   * @brief 初始化管理器
   * @details
   * 初始化检测器管理器，加载所有检测器插件并创建实例。
   */
  void init();

  /**
   * @brief 配置管理器
   * @param config 故障配置项列表
   */
  void configure(const std::vector<FaultCfgItem>& config);

  /**
   * @brief 统一检测接口(对外通用接口)
   * @param topic_name 组件名称
   * @param msg 原始数据消息指针
   * @return 检测到的故障事件列表
   */
  std::vector<FaultEvent> detect(const std::string& topic_name, const std::shared_ptr<void>& msg) const;

 private:
  bool registerDetector(const std::string& topic_name, std::shared_ptr<FaultDetector> detector);

 private:
  std::map<std::string, std::shared_ptr<FaultDetector>> detectors_;  ///< 检测器集合
  mutable std::shared_mutex mutex_;                                  /// < 检测器集合锁
};

#endif  // FAULT_DETECTOR_MANAGER_HPP