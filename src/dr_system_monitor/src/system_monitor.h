#pragma once

#include <memory>
#include <string>

/**
 * @brief 系统监控模块
 * @details 封装所有系统监控相关的采集、检测、发布逻辑
 */
class SystemMonitor {
 public:
  SystemMonitor();
  ~SystemMonitor();

  // 禁止拷贝和移动
  SystemMonitor(const SystemMonitor&) = delete;
  SystemMonitor& operator=(const SystemMonitor&) = delete;
  SystemMonitor(SystemMonitor&&) noexcept = delete;
  SystemMonitor& operator=(SystemMonitor&&) noexcept = delete;

  /**
   * @brief 运行系统监控服务
   * @param argc 命令行参数个数
   * @param argv 命令行参数数组
   * @return 成功返回 true，失败返回 false
   */
  bool run(int argc, char* argv[]);

 private:
  // PIMPL 模式，隐藏内部实现细节
  class Impl;
  std::unique_ptr<Impl> impl_;
};
