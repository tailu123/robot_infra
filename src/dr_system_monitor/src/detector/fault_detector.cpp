
/**
 * @file fault_detector.cpp
 * @brief 故障检测器基类实现
 */

#include "fault_detector.hpp"

#include "log.h"

void FaultDetector::configure(const std::vector<FaultCfgItem>& config, const std::string& topic_name) {
  if (config.empty()) {
    return;
  }
  LOG_INFO("FaultDetector::configure %s config_size=%zu", topic_name.c_str(), config.size());

  std::unique_lock<std::shared_mutex> lock(mutex_);
  topic_name_ = topic_name;
  configs_map_.clear();

  for (const auto& item : config) {
    FaultConfig cfg;
    cfg.name = item.name;
    cfg.code = item.code;
    cfg.severity = item.severity;
    cfg.conditions = item.conditions;
    configs_map_[cfg.code] = cfg;
  }
}
