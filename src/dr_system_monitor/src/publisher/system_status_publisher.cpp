#include "system_status_publisher.h"

using CPUStatus = drdds::msg::CPUStatus;
using FileSystemStatus = drdds::msg::FileSystemStatus;
using NetworkStatus = drdds::msg::NetworkStatus;
using MemoryStatus = drdds::msg::MemoryStatus;
using ProcessStatus = drdds::msg::ProcessStatus;

bool SystemStatusPublisher::init(const std::string& resource_id) {
  cpu_pub_ = std::make_unique<ChannelCPUStatus>("/cpu_status", 0);
  fs_pub_ = std::make_unique<ChannelFileSystemStatus>("/filesystem_status", 0);
  net_pub_ = std::make_unique<ChannelNetworkStatus>("/network_status", 0);
  mem_pub_ = std::make_unique<ChannelMemoryStatus>("/memory_status", 0);
  process_pub_ = std::make_unique<ChannelProcessStatus>("/process_status", 0);

  return (cpu_pub_ && fs_pub_ && net_pub_ && mem_pub_);
}

void SystemStatusPublisher::pubCpu(const CPUStatus& msg) {
  if (cpu_pub_) cpu_pub_->Write(&msg);
}

void SystemStatusPublisher::pubFilesystems(const std::vector<FileSystemStatus>& msgs) {
  if (fs_pub_) {
    for (const auto& msg : msgs) {
      fs_pub_->Write(&msg);
    }
  }
}

void SystemStatusPublisher::pubNetworks(const std::vector<NetworkStatus>& msgs) {
  if (net_pub_) {
    for (const auto& msg : msgs) {
      net_pub_->Write(&msg);
    }
  }
}

void SystemStatusPublisher::pubMemory(const MemoryStatus& msg) {
  if (mem_pub_) mem_pub_->Write(&msg);
}

void SystemStatusPublisher::pubProcesses(const std::vector<ProcessStatus>& msgs) {
  if (process_pub_) {
    for (const auto& msg : msgs) {
      process_pub_->Write(&msg);
    }
  }
}
