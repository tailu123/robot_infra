/**
 * @file fault_detector_memory.cpp
 * @brief 内存故障检测器实现
 */

#include "fault_detector_memory.hpp"

#include <algorithm>
#include <chrono>
#include <sstream>

#include "dem/level_monitor.hpp"
#include "log.h"

using namespace drdds;

using FaultEvent = drdds::msg::FaultEvent;
using MemoryStatus = drdds::msg::MemoryStatus;

FaultDetectorMemory::FaultDetectorMemory() = default;

void FaultDetectorMemory::configure(const std::vector<FaultCfgItem>& config, const std::string& topic_name) {
  std::vector<FaultCfgItem> mem_cfgs;
  for (const auto& item : config) {
    uint32_t code = item.code;
    if (code == FaultCode::MEM_AVAILABLE_LOW) {
      mem_cfgs.push_back(item);
    }
  }

  FaultDetector::configure(mem_cfgs, topic_name);
  monitors_.clear();
}

std::vector<FaultEvent> FaultDetectorMemory::detect(const std::shared_ptr<void>& msg) {
  std::unique_lock<std::shared_mutex> lock(mutex_);

  auto memory_data = std::static_pointer_cast<MemoryStatus>(msg);
  std::vector<FaultEvent> events;
  if (!memory_data) {
    LOG_DEBUG("false, memory_data null");
    return events;
  }

  // 获取soc_id作为资源标识
  const std::string& soc_id = memory_data->soc_id();
  if (soc_id.empty()) {
    LOG_DEBUG("soc_id is empty, skip detection");
    return events;
  }

  // 1. 检查该soc_id的数据是否变化
  auto last_it = last_data_map_.find(soc_id);
  if (last_it != last_data_map_.end()) {
    auto& last_data = last_it->second;
    if (last_data->mem_available_kb() == memory_data->mem_available_kb()) {
      LOG_DEBUG("[%s] data unchanged, skip", soc_id.c_str());
      return events;
    }
  }

  // 保存当前数据
  last_data_map_[soc_id] = memory_data;

  // 获取当前时间
  auto now = std::chrono::system_clock::now();

  // 2. 遍历所有配置项进行故障检测
  for (const auto& [code, cfg] : configs_map_) {
    auto monitor_key = soc_id + ":" + std::to_string(code);
    if (monitors_.find(monitor_key) == monitors_.end()) {
      auto levelCfg = parseThresholdCondition(cfg.conditions);
      if (!levelCfg.has_value() || !monitors_[monitor_key].configure(*levelCfg)) {
        LOG_DEBUG("Failed to configure monitor for %s", monitor_key.c_str());
        continue;
      }
    }

    // 3. 获取当前值
    uint32_t current = 0;
    if (code == FaultCode::MEM_AVAILABLE_LOW) {
      current = memory_data->mem_available_kb();  // 可用内存KB数
    }

    // 4. 检测故障状态
    auto event_info = monitors_[monitor_key].detect(current);
    if (!event_info.has_value()) {
      continue;
    }

    // 产生故障事件
    FaultEvent event;
    event.name(cfg.name);
    event.code(cfg.code);
    event.timestamp(timePointToMsg(now));
    event.resources({soc_id});
    // 阈值监控器动态确定severity
    event.severities(toSeverityVec(event_info->new_severity));
    event.type(static_cast<uint8_t>(event_info->fault_type));

    events.push_back(event);
  }

  if (!events.empty()) {
    LOG_INFO("[%s] mem_available_kb[%u]", soc_id.c_str(), memory_data->mem_available_kb());
  }

  return events;
}
