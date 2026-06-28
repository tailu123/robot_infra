/**
 * @file fault_detector_filesystem.hpp
 * @brief 文件系统故障检测器
 */

#ifndef FAULT_DETECTOR_FILESYSTEM_HPP
#define FAULT_DETECTOR_FILESYSTEM_HPP

#include "dem/level_monitor.hpp"
#include "fault_detector.hpp"

/**
 * @brief 文件系统故障检测器
 * @details 检测文件系统相关的故障：容量使用率、Inode使用率等，使用多级阈值监控
 */
class FaultDetectorFileSystem : public FaultDetector {
 public:
  using FaultEvent = drdds::msg::FaultEvent;
  using FileSystemStatus = drdds::msg::FileSystemStatus;

  FaultDetectorFileSystem();
  ~FaultDetectorFileSystem() override = default;

  /**
   * @brief 配置检测器
   * @param config YAML配置节点
   * @param topic_name 组件名称
   */
  void configure(const std::vector<FaultCfgItem>& config, const std::string& topic_name) override;

  /**
   * @brief 执行文件系统故障检测
   * @param msg 原始数据消息指针 (FileSystemStatus)
   * @return 检测到的故障事件列表
   */
  std::vector<FaultEvent> detect(const std::shared_ptr<void>& msg) override;

 private:
  // 每个resource_id的上次数据, 用于判断数据是否变化
  std::map<std::string, std::shared_ptr<FileSystemStatus>> last_data_map_;

  // 多级阈值监控器映射: key = resource_id + ":" + name
  std::map<std::string, LevelMonitor<uint32_t>> monitors_;
};

#endif  // FAULT_DETECTOR_FILESYSTEM_HPP
