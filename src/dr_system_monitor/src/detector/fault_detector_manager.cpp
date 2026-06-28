/**
 * @file fault_detector_manager.cpp
 * @brief 故障检测器管理器实现
 */

#include "fault_detector_manager.hpp"

#include "fault_detector_cpu.hpp"
#include "fault_detector_filesystem.hpp"
#include "fault_detector_memory.hpp"
#include "fault_detector_network.hpp"
#include "log.h"

using namespace drdds;
using FaultEvent = drdds::msg::FaultEvent;

void FaultDetectorManager::init() {
  LOG_INFO("FaultDetectorManager::init begin");
  registerDetector("/cpu_status", std::make_shared<FaultDetectorCPU>());
  registerDetector("/memory_status", std::make_shared<FaultDetectorMemory>());
  registerDetector("/filesystem_status", std::make_shared<FaultDetectorFileSystem>());
  registerDetector("/network_status", std::make_shared<FaultDetectorNetwork>());

  LOG_INFO("FaultDetectorManager::init end");
}

void FaultDetectorManager::configure(const std::vector<FaultCfgItem>& config) {
  if (config.empty()) {
    LOG_ERROR("FaultDetectorManager::configure config is empty");
    return;
  }

  for (const auto& [topic, detector] : detectors_) {
    if (!detector) {
      continue;
    }

    // 配置检测器
    try {
      detector->configure(config, topic);
      LOG_INFO("Creating detector for topic: %s success", topic.c_str());
    } catch (const std::exception& e) {
      LOG_ERROR("Failed to configure detector for topic: %s, error: %s", topic.c_str(), e.what());
      continue;
    }
  }
  LOG_INFO("FaultDetectorManager::configure end\n");
}

bool FaultDetectorManager::registerDetector(const std::string& topic_name, std::shared_ptr<FaultDetector> detector) {
  std::unique_lock<std::shared_mutex> lock(mutex_);
  if (detectors_.find(topic_name) == detectors_.end()) {
    detectors_[topic_name] = detector;
  }
  return true;
}

// 返回false表示未检测到故障
std::vector<FaultEvent> FaultDetectorManager::detect(const std::string& topic_name,
                                                     const std::shared_ptr<void>& msg) const {
  std::shared_lock<std::shared_mutex> lock(mutex_);
  std::vector<FaultEvent> result;
  auto it = detectors_.find(topic_name);
  if (it != detectors_.end()) {
    result = it->second->detect(msg);
  }
  return result;
}
