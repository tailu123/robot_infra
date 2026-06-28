/**
 * @file fault_detector_filesystem.cpp
 * @brief 文件系统故障检测器实现
 */

#include "fault_detector_filesystem.hpp"

#include <algorithm>
#include <sstream>

#include "dem/level_monitor.hpp"
#include "log.h"

using namespace drdds;

using FaultEvent = drdds::msg::FaultEvent;
using FileSystemStatus = drdds::msg::FileSystemStatus;

FaultDetectorFileSystem::FaultDetectorFileSystem() = default;

void FaultDetectorFileSystem::configure(const std::vector<FaultCfgItem>& config, const std::string& topic_name) {
  std::vector<FaultCfgItem> fs_cfgs;
  for (const auto& item : config) {
    uint32_t code = item.code;
    if (code == FaultCode::FS_USAGE_HIGH || code == FaultCode::FS_INODE_HIGH) {
      fs_cfgs.push_back(item);
    }
  }

  FaultDetector::configure(fs_cfgs, topic_name);
  monitors_.clear();
}

std::vector<FaultEvent> FaultDetectorFileSystem::detect(const std::shared_ptr<void>& msg) {
  std::unique_lock<std::shared_mutex> lock(mutex_);

  auto fs_data = std::static_pointer_cast<FileSystemStatus>(msg);
  std::vector<FaultEvent> events;
  if (!fs_data) {
    LOG_DEBUG("false, fs_data null");
    return events;
  }

  const std::string& soc_id = fs_data->soc_id();
  if (soc_id.empty()) {
    LOG_DEBUG("soc_id is empty, skip detection");
    return events;
  }

  // 检查mount_point是否为空
  if (fs_data->mount_point().empty()) {
    LOG_WARN("mount_point is empty, skip detection");
    return events;
  }

  // 构造完整的资源标识：soc_id + mount_point
  std::string resource_id = soc_id + ":" + fs_data->mount_point();

  // 检查数据是否变化
  auto last_it = last_data_map_.find(resource_id);
  if (last_it != last_data_map_.end()) {
    auto& last_data = last_it->second;
    if (last_data->total_bytes() == fs_data->total_bytes() && last_data->used_bytes() == fs_data->used_bytes() &&
        last_data->used_inodes() == fs_data->used_inodes() && last_data->device_path() == fs_data->device_path() &&
        last_data->is_readonly() == fs_data->is_readonly()) {
      return events;
    }
  }

  last_data_map_[resource_id] = fs_data;

  // 计算容量百分比和inode百分比
  uint32_t usage_percent = 0;
  if (fs_data->total_bytes() > 0) {
    usage_percent = (fs_data->used_bytes() * 100) / fs_data->total_bytes();
  }

  uint32_t inode_usage_percent = 0;
  uint32_t total_inodes = fs_data->used_inodes() + fs_data->free_inodes();
  if (total_inodes > 0) {
    inode_usage_percent = (fs_data->used_inodes() * 100) / total_inodes;
  }

  std::map<uint32_t, uint32_t> rawData = {
      {FaultCode::FS_USAGE_HIGH, usage_percent},
      {FaultCode::FS_INODE_HIGH, inode_usage_percent},
  };

  auto now = std::chrono::system_clock::now();

  for (const auto& [code, cfg] : configs_map_) {
    if (rawData.find(code) == rawData.end()) {
      continue;
    }

    // Check if the filesystem is excepted (using conditions[0].except)
    bool is_excepted = false;
    if (!cfg.conditions.empty() && !cfg.conditions[0].except.empty()) {
      for (const auto& excepted : cfg.conditions[0].except) {
        if (fs_data->mount_point() == excepted) {
          LOG_DEBUG("Filesystem %s is excepted, skipping monitoring", resource_id.c_str());
          is_excepted = true;
          break;
        }
      }
    }
    if (is_excepted) {
      continue;
    }

    auto monitor_key = resource_id + ":" + std::to_string(code);
    if (monitors_.find(monitor_key) == monitors_.end()) {
      auto levelCfg = parseThresholdCondition(cfg.conditions);
      if (!levelCfg.has_value() || !monitors_[monitor_key].configure(*levelCfg)) {
        LOG_DEBUG("Failed to configure monitor for %s", monitor_key.c_str());
        continue;
      }
    }

    uint32_t current = rawData[code];
    auto event_info = monitors_[monitor_key].detect(current);
    if (!event_info.has_value()) {
      continue;
    }

    FaultEvent event;
    event.name(cfg.name);
    event.code(cfg.code);
    event.timestamp(timePointToMsg(now));
    event.resources({resource_id});
    event.type(static_cast<uint8_t>(event_info->fault_type));
    // 阈值监控器动态确定severity
    event.severities(toSeverityVec(event_info->new_severity));

    events.push_back(event);
  }

  if (!events.empty()) {
    LOG_INFO("[%s] fs[%s] usage[%u] inode_usage[%u] ", soc_id.c_str(), fs_data->mount_point().c_str(), usage_percent,
             inode_usage_percent);
  }

  return events;
}
