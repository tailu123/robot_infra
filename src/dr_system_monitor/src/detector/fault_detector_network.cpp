/**
 * @file fault_detector_network.cpp
 * @brief 网络故障检测器实现
 */

#include "fault_detector_network.hpp"

#include <algorithm>
#include <chrono>
#include <sstream>

#include "dem/level_monitor.hpp"
#include "log.h"

using namespace drdds;

using FaultEvent = drdds::msg::FaultEvent;
using NetworkStatus = drdds::msg::NetworkStatus;

FaultDetectorNetwork::FaultDetectorNetwork() = default;

void FaultDetectorNetwork::configure(const std::vector<FaultCfgItem>& config, const std::string& topic_name) {
  std::vector<FaultCfgItem> net_cfgs;
  for (const auto& item : config) {
    uint32_t code = item.code;
    if (code == FaultCode::NET_TX_HIGH || code == FaultCode::NET_RX_HIGH || code == FaultCode::NET_LINK_DOWN) {
      net_cfgs.push_back(item);
    }
  }

  FaultDetector::configure(net_cfgs, topic_name);
  monitors_.clear();
}

std::vector<FaultEvent> FaultDetectorNetwork::detect(const std::shared_ptr<void>& msg) {
  std::unique_lock<std::shared_mutex> lock(mutex_);

  auto network_data = std::static_pointer_cast<NetworkStatus>(msg);
  // 1. 参数校验：确保输入参数有效
  std::vector<FaultEvent> events;
  if (!network_data) {
    LOG_DEBUG("false, network_data null");
    return events;
  }

  const std::string& soc_id = network_data->soc_id();
  if (soc_id.empty()) {
    LOG_DEBUG("soc_id is empty, skip detection");
    return events;
  }

  // 检查interface是否为空
  if (network_data->iface().empty()) {
    LOG_WARN("iface is empty, skip detection");
    return events;
  }

  // 构造完整的资源标识：soc_id + iface
  std::string resource_id = soc_id + ":" + network_data->iface();

  auto last_it = last_data_map_.find(resource_id);
  if (last_it != last_data_map_.end()) {
    auto& last_data = last_it->second;
    if (last_data->tx_bytes_per_sec() == network_data->tx_bytes_per_sec() &&
        last_data->rx_bytes_per_sec() == network_data->rx_bytes_per_sec() &&
        last_data->is_up() == network_data->is_up() && last_data->iface() == network_data->iface()) {
      LOG_DEBUG("[%s] data unchanged, skip", resource_id.c_str());
      return events;
    }
  }

  last_data_map_[resource_id] = network_data;
  auto now = std::chrono::system_clock::now();

  // 辅助 lambda：创建故障事件（severity 从 LevelMonitor 动态获取）
  auto createEvent = [&](FaultType type, const FaultConfig& cfg, Severity severity) {
    FaultEvent event;
    event.name(cfg.name);
    event.code(cfg.code);
    event.timestamp(timePointToMsg(now));
    event.resources({resource_id});
    event.severities(toSeverityVec(severity));
    event.type(static_cast<uint8_t>(type));
    event.grouped(false);
    return event;
  };

  for (const auto& [code, cfg] : configs_map_) {
    auto monitor_key = resource_id + ":" + std::to_string(code);

    // 处理 exclude 条件（从 conditions[0].except）
    bool exclude = false;
    if (!cfg.conditions.empty() && !cfg.conditions[0].except.empty()) {
      for (const auto& name : cfg.conditions[0].except) {
        if (name == network_data->iface()) {
          exclude = true;
          break;
        }
      }
    }
    if (exclude) {
      continue;
    }

    // NET_LINK_DOWN：布尔状态检测（网口up/down），带状态跟踪去重
    if (code == FaultCode::NET_LINK_DOWN) {
      bool current_up = network_data->is_up();
      auto link_it = link_states_.find(resource_id);
      bool was_up = (link_it != link_states_.end()) ? link_it->second : true;  // 默认初始状态为up

      if (current_up != was_up) {
        // 状态发生变化，生成事件
        events.push_back(createEvent(current_up ? FaultType::STOP : FaultType::START, cfg, cfg.severity));
        link_states_[resource_id] = current_up;
      }
      continue;
    }

    // thresholds 策略使用 LevelMonitor
    if (monitors_.find(monitor_key) == monitors_.end()) {
      auto levelCfg = parseThresholdCondition(cfg.conditions);
      if (!levelCfg.has_value() || !monitors_[monitor_key].configure(*levelCfg)) {
        LOG_DEBUG("Failed to configure monitor for %s", monitor_key.c_str());
        continue;
      }
    }

    uint32_t current = 0;
    if (code == FaultCode::NET_TX_HIGH) {
      current = static_cast<uint32_t>(network_data->tx_bytes_per_sec() / (1024.0f * 1024.0f));
    } else if (code == FaultCode::NET_RX_HIGH) {
      current = static_cast<uint32_t>(network_data->rx_bytes_per_sec() / (1024.0f * 1024.0f));
    }

    auto event_info = monitors_[monitor_key].detect(current);
    if (!event_info.has_value()) {
      continue;
    }

    LOG_INFO("[%s] %s current[%u] ", resource_id.c_str(), cfg.name.c_str(), current);
    events.push_back(createEvent(event_info->fault_type, cfg, event_info->new_severity));
  }

  return events;
}
