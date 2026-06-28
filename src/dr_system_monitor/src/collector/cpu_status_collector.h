#pragma once

#include <string>

#include "system_types.h"

class CpuStatusCollector {
 public:
  CpuStatusCollector();

  // 一次完整采集（非阻塞）：
  // - 使用内部状态的差分计算 avg/core 利用率（不阻塞主循环）
  // - 读取温度
  // - 读取频率(若可用)
  // 首次调用返回 0 利用率，第二次及以后返回正确计算的利用率
  CpuRaw collect() const;

 private:
  // /proc/stat 解析
  bool readProcStat(CpuCoreCounters& total, std::vector<CpuCoreCounters>& cores) const;

  // 利用率计算(使用上次采样数据 + 差分, 非阻塞)
  CpuUsageInfo computeUsage() const;

  // 温度
  CpuTempsInfo readTemps() const;
  void detectThermalSensors();

  // 频率
  CpuFreqInfo readFreqs() const;
  void detectFreqPaths();

 private:
  struct ThermalSensorPath {
    std::string type;
    std::string temp_path;
  };

  struct CpuFreqPath {
    std::string cur_freq_path;  // scaling_cur_freq
    std::string max_freq_path;  // cpuinfo_max_freq
    std::string min_freq_path;  // cpuinfo_min_freq
    std::string gov_path;       // scaling_governor
  };

  size_t core_count_ = 0;
  std::vector<ThermalSensorPath> thermal_sensors_;
  std::vector<CpuFreqPath> freq_paths_;

  // CPU 利用率差分计算的状态
  mutable CpuCoreCounters last_total_;
  mutable std::vector<CpuCoreCounters> last_cores_;
  mutable TimeStamp last_sample_time_;
  mutable bool first_sample_ = true;
};
