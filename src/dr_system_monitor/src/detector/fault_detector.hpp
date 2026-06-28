/**
 * @file fault_detector.hpp
 * @brief 故障检测器基类
 * @details 定义所有故障检测器的抽象接口
 */

#ifndef FAULT_DETECTOR_HPP
#define FAULT_DETECTOR_HPP

#include <cstdint>
#include <map>
#include <memory>
#include <shared_mutex>
#include <string>
#include <vector>

#include "dem/common.hpp"
#include "drdds/core/common_type.h"

/**
 * @brief 故障配置结构体
 * @details 统一存储故障配置信息
 */
struct FaultConfig {
  std::string name;                        ///< 故障名称
  uint32_t code;                           ///< 故障代码
  Severity severity;                       ///< 严重程度
  std::vector<FaultCondition> conditions;  ///< 强类型条件列表
};

/**
 * @brief 故障检测器基类
 * @details 所有具体的故障检测器必须继承此类, 只负责检测逻辑, 不维护全局状态
 */
class FaultDetector {
 public:
  using FaultEvent = drdds::msg::FaultEvent;
  FaultDetector() = default;
  virtual ~FaultDetector() = default;

  /**
   * @brief 配置检测器
   * @param config 故障配置项列表
   * @param topic_name 组件名称
   */
  virtual void configure(const std::vector<FaultCfgItem>& config, const std::string& topic_name);

  /**
   * @brief 执行检测 (纯虚函数)
   * @param msg 原始数据消息指针
   * @return 检测到的故障事件列表
   */
  virtual std::vector<FaultEvent> detect(const std::shared_ptr<void>& msg) = 0;

 protected:
  std::string topic_name_;                       ///< 组件名称(Topic名称, 如"/cpu_status")
  std::map<uint32_t, FaultConfig> configs_map_;  ///< 统一配置结构体列表 map (key=fault code)
  mutable std::shared_mutex mutex_;              ///< 读写锁

  // 多实例状态管理：每个resource_id维护独立的故障状态
  // key: resource_id (e.g.,  "CPU_103",  "Memory_0")
  // value: 该resource的活跃故障映射 (fault_name -> FaultEvent)
};

using FaultDetectorPtr = std::shared_ptr<FaultDetector>;
using FaultDetectorUniquePtr = std::unique_ptr<FaultDetector>;

#endif  // FAULT_DETECTOR_HPP
