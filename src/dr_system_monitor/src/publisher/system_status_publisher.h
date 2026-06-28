#pragma once

#include <memory>
#include <string>

#include "drdds/core/common_type.h"

class SystemStatusPublisher {
  using CPUStatus = drdds::msg::CPUStatus;
  using FileSystemStatus = drdds::msg::FileSystemStatus;
  using NetworkStatus = drdds::msg::NetworkStatus;
  using MemoryStatus = drdds::msg::MemoryStatus;
  using ProcessStatus = drdds::msg::ProcessStatus;

 public:
  SystemStatusPublisher() = default;

  bool init(const std::string& resource_id);

  void pubCpu(const CPUStatus& msg);
  void pubFilesystems(const std::vector<FileSystemStatus>& msgs);
  void pubNetworks(const std::vector<NetworkStatus>& msgs);
  void pubMemory(const MemoryStatus& msg);
  void pubProcesses(const std::vector<ProcessStatus>& msgs);

 private:
  std::unique_ptr<ChannelCPUStatus> cpu_pub_;
  std::unique_ptr<ChannelFileSystemStatus> fs_pub_;
  std::unique_ptr<ChannelNetworkStatus> net_pub_;
  std::unique_ptr<ChannelMemoryStatus> mem_pub_;
  std::unique_ptr<ChannelProcessStatus> process_pub_;
};
