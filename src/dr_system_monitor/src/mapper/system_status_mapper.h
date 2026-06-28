#pragma once

#include <string>
#include <vector>

#include "drdds/core/common_type.h"
#include "system_types.h"

class SystemStatusMapper {
  using CPUStatus = drdds::msg::CPUStatus;
  using FSStatus = drdds::msg::FileSystemStatus;
  using NetworkStatus = drdds::msg::NetworkStatus;
  using MemoryStatus = drdds::msg::MemoryStatus;
  using ProcessStatus = drdds::msg::ProcessStatus;

 public:
  CPUStatus mapCpu(const std::string& res_id, const TimeStamp& ts, const CpuRaw& raw) const;

  MemoryStatus mapMemory(const std::string& res_id, const TimeStamp& ts, const MemoryRaw& raw) const;

  std::vector<FSStatus> mapFilesystem(const std::string& res_id, const TimeStamp& ts, const FilesystemRaw& raw) const;

  std::vector<NetworkStatus> mapNetwork(const std::string& res_id, const TimeStamp& ts, const NetworkRaw& raw) const;

  std::vector<ProcessStatus> mapProcess(const std::string& res_id, const TimeStamp& ts, const ProcessRaw& raw) const;
};
