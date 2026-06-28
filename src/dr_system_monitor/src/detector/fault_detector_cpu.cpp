/**
 * @file fault_detector_cpu.cpp
 * @brief CPU故障检测器实现
 */

#include "fault_detector_cpu.hpp"

#include <algorithm>
#include <chrono>
#include <map>
#include <sstream>

#include "dem/level_monitor.hpp"
#include "log.h"

using namespace drdds;

using FaultEvent = drdds::msg::FaultEvent;
using CPUStatus = drdds::msg::CPUStatus;

FaultDetectorCPU::FaultDetectorCPU() {}

void FaultDetectorCPU::configure(const std::vector<FaultCfgItem>& config, const std::string& topic_name) {
  std::vector<FaultCfgItem> cpu_cfgs;
  for (const auto& item : config) {
    uint32_t code = item.code;
    if (code == FaultCode::CPU_TEMP_HIGH || code == FaultCode::CPU_USAGE_HIGH || code == FaultCode::CPU_FREQ_LOW) {
      cpu_cfgs.push_back(item);
    }
  }

  FaultDetector::configure(cpu_cfgs, topic_name);
  monitors_.clear();
}

std::vector<FaultEvent> FaultDetectorCPU::detect(const std::shared_ptr<void>& msg) {
  std::unique_lock<std::shared_mutex> lock(mutex_);

  auto cpu_data = std::static_pointer_cast<CPUStatus>(msg);
  std::vector<FaultEvent> events;
  if (!cpu_data) {
    LOG_DEBUG("false, cpu_data null");
    return events;
  }

  // 获取soc_id作为资源标识
  const std::string& soc_id = cpu_data->soc_id();
  if (soc_id.empty()) {
    LOG_DEBUG("soc_id is empty, skip detection");
    return events;
  }

  // 去掉数据变化检查, 新增了次数统计
  // // 1. 检查该soc_id的数据是否变化
  // auto last_it = last_data_map_.find(soc_id);
  // if (last_it != last_data_map_.end()) {
  //   if (isDataSame(last_it->second, cpu_data)) {
  //     LOG_DEBUG("[%s] data unchanged, skip", soc_id.c_str());
  //     return events;
  //   }
  // }

  // 保存当前数据
  last_data_map_[soc_id] = cpu_data;

  // 2. 构造原始数据
  // 温度：直接使用 package_temp (单位：°C)
  uint32_t max_temp = 0;
  const auto& temps = cpu_data->temps();
  if (!temps.empty()) {
    max_temp = *std::max_element(temps.begin(), temps.end());
  }
  max_temp = std::max(max_temp, static_cast<uint32_t>(cpu_data->package_temp()));

  // 使用率：直接使用 avg_util (单位：%)
  uint32_t max_usage = 0;
  const auto& util = cpu_data->util();
  if (!util.empty()) {
    max_usage = *std::max_element(util.begin(), util.end());
  }
  max_usage = std::max(max_usage, static_cast<uint32_t>(cpu_data->avg_util()));

  uint32_t min_frequency = calculateMinFrequencyRatio(cpu_data);

  LOG_DEBUG("[%s] temp[%u] usage[%u] freq_pct[%u]", soc_id.c_str(), max_temp, max_usage, min_frequency);

  std::map<uint32_t, uint32_t> rawData = {
      {FaultCode::CPU_TEMP_HIGH, max_temp},
      {FaultCode::CPU_USAGE_HIGH, max_usage},
      {FaultCode::CPU_FREQ_LOW, min_frequency},
  };

  // 获取当前时间
  auto now = std::chrono::system_clock::now();

  // 3. 遍历所有配置项进行故障检测
  for (const auto& [code, cfg] : configs_map_) {
    if (rawData.find(code) == rawData.end()) {
      // 该fault对应的rawData不存在
      continue;
    }

    uint32_t current = rawData[code];

    // 初始化或获取该fault的monitor
    auto monitor_key = soc_id + ":" + std::to_string(cfg.code);
    if (monitors_.find(monitor_key) == monitors_.end()) {
      auto levelCfg = parseThresholdCondition(cfg.conditions);
      if (!levelCfg.has_value() || !monitors_[monitor_key].configure(*levelCfg)) {
        LOG_DEBUG("Failed to configure monitor for %s", monitor_key.c_str());
        continue;
      }
    }

    auto event = monitors_[monitor_key].detect(current);
    if (!event.has_value()) {
      continue;
    }

    FaultEvent info;
    info.name(cfg.name);
    info.code(cfg.code);
    info.timestamp(timePointToMsg(now));
    info.resources({soc_id});
    info.type(static_cast<uint8_t>(event->fault_type));
    // 阈值监控器动态确定severity
    info.severities(toSeverityVec(event->new_severity));

    events.push_back(info);
  }
  if (!events.empty()) {
    LOG_INFO("[%s] temp[%u] usage[%u] freq_pct[%u]", soc_id.c_str(), max_temp, max_usage, min_frequency);
  }

  return events;
}

bool FaultDetectorCPU::isDataSame(const std::shared_ptr<CPUStatus>& last_data,
                                  const std::shared_ptr<CPUStatus>& cpu_data) const {
  // 比较除时间戳外的所有字段
  return last_data->soc_id() == cpu_data->soc_id() && last_data->package_temp() == cpu_data->package_temp() &&
         last_data->temps() == cpu_data->temps() && last_data->avg_util() == cpu_data->avg_util() &&
         last_data->util() == cpu_data->util() && last_data->cur_freq_khz() == cpu_data->cur_freq_khz() &&
         last_data->hw_max_freq_khz() == cpu_data->hw_max_freq_khz() &&
         last_data->hw_min_freq_khz() == cpu_data->hw_min_freq_khz() &&
         last_data->gov_policy() == cpu_data->gov_policy();
}

uint32_t FaultDetectorCPU::calculateMinFrequencyRatio(const std::shared_ptr<CPUStatus>& cpu_data) const {
  uint32_t min_frequency = 0;
  const auto& cur_freq_khz = cpu_data->cur_freq_khz();
  const auto& hw_max_freq_khz = cpu_data->hw_max_freq_khz();

  // 计算频率使用率百分比: (cur_freq / max_freq) * 100
  if (!cur_freq_khz.empty() && !hw_max_freq_khz.empty() && cur_freq_khz.size() == hw_max_freq_khz.size()) {
    // 求最小的频率使用率百分比
    uint32_t min_freq_ratio = 100;  // 默认为100%
    for (size_t i = 0; i < cur_freq_khz.size(); ++i) {
      if (hw_max_freq_khz[i] > 0) {
        uint32_t freq_ratio = (cur_freq_khz[i] * 100) / hw_max_freq_khz[i];
        min_freq_ratio = std::min(min_freq_ratio, freq_ratio);
      }
    }
    min_frequency = min_freq_ratio;
  } else if (!cur_freq_khz.empty()) {
    // 如果没有max_freq, 直接使用min_freq作为预警值
    const auto& hw_min_freq_khz = cpu_data->hw_min_freq_khz();
    if (!hw_min_freq_khz.empty()) {
      min_frequency = *std::min_element(hw_min_freq_khz.begin(), hw_min_freq_khz.end());
    }
  }
  return min_frequency;
}
