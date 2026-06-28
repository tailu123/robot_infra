#include "cpu_status_collector.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

extern void trim_end(std::string& s);

using namespace std::chrono_literals;

namespace fs = std::filesystem;

// Helper functions for CPU status collection
namespace {

bool readFileFirstLine(const std::string& path, std::string& out) {
  std::ifstream ifs(path);
  if (!ifs.is_open()) {
    return false;
  }
  return static_cast<bool>(std::getline(ifs, out));
}

bool readUint64sFromLine(const std::string& line, CpuCoreCounters& out) {
  std::istringstream iss(line);
  std::string label;
  iss >> label;  // "cpu" / "cpu0" ...

  // 读取前 10 个字段，后面字段忽略
  iss >> out.user >> out.nice >> out.system >> out.idle >> out.iowait >> out.irq >> out.softirq >> out.steal >>
      out.guest >> out.guest_nice;

  return !iss.fail();
}

uint64_t totalTime(const CpuCoreCounters& c) {
  return c.user + c.nice + c.system + c.idle + c.iowait + c.irq + c.softirq + c.steal;
  // delete c.guest + c.guest_nice, = htop output, becase of guest in user
}

uint64_t idleTime(const CpuCoreCounters& c) { return c.idle + c.iowait; }

}  // namespace

CpuStatusCollector::CpuStatusCollector() {
  // 探测核心数
  CpuCoreCounters total;
  std::vector<CpuCoreCounters> cores;
  if (readProcStat(total, cores)) {
    core_count_ = cores.size();
  } else {
    core_count_ = 1;
  }

  detectThermalSensors();
  detectFreqPaths();
}

CpuRaw CpuStatusCollector::collect() const {
  CpuRaw raw;

  // 1. 采集利用率(内部双采样 + 差分)
  raw.usage = computeUsage();

  // 2. 温度
  raw.temps = readTemps();

  // 3. 频率
  raw.freqs = readFreqs();

  return raw;
}

bool CpuStatusCollector::readProcStat(CpuCoreCounters& total, std::vector<CpuCoreCounters>& cores) const {
  std::ifstream ifs("/proc/stat");
  if (!ifs.is_open()) {
    return false;
  }

  std::string line;
  bool have_total = false;
  cores.clear();

  while (std::getline(ifs, line)) {
    if (line.rfind("cpu", 0) == 0) {  // 行首以 "cpu" 开头
      CpuCoreCounters counters{};
      if (!readUint64sFromLine(line, counters)) {
        continue;
      }

      if (!have_total && line.compare(0, 4, "cpu ") == 0) {
        total = counters;
        have_total = true;
      } else if (line.size() > 3 && std::isdigit(static_cast<unsigned char>(line[3]))) {
        cores.push_back(counters);
      }
    }
  }

  return have_total && !cores.empty();
}

CpuUsageInfo CpuStatusCollector::computeUsage() const {
  CpuUsageInfo usage;

  CpuCoreCounters current_total;
  std::vector<CpuCoreCounters> current_cores;

  if (!readProcStat(current_total, current_cores)) {
    return usage;  // 读取失败，返回空结构(所有值为 0)
  }

  // 第一次采样，记录数据并返回 0
  if (first_sample_) {
    last_total_ = current_total;
    last_cores_ = current_cores;
    last_sample_time_ = TimeStamp::now();
    first_sample_ = false;
    return usage;  // 所有值为 0
  }

  // 计算时间差（秒为单位）
  TimeStamp current_time = TimeStamp::now();
  double elapsed_sec = (current_time.sec - last_sample_time_.sec) + (current_time.nsec - last_sample_time_.nsec) / 1e9;

  // 数据有效性检查
  if (elapsed_sec < 0.1) {  // 少于 100ms 则跳过计算
    return usage;
  }

  // 计算差分利用率
  const auto total_diff = totalTime(current_total) - totalTime(last_total_);
  const auto idle_diff_total = idleTime(current_total) - idleTime(last_total_);

  if (total_diff > 0) {
    double util = 100.0 * (1.0 - static_cast<double>(idle_diff_total) / static_cast<double>(total_diff));
    usage.avg_util_pct = std::clamp(util, 0.0, 100.0);
  }

  // 计算各核利用率
  const size_t n = current_cores.size();
  if (n == last_cores_.size()) {
    usage.core_util_pct.resize(n, 0.0);
    for (size_t i = 0; i < n; ++i) {
      const auto td = totalTime(current_cores[i]) - totalTime(last_cores_[i]);
      const auto id = idleTime(current_cores[i]) - idleTime(last_cores_[i]);
      if (td > 0) {
        double util = 100.0 * (1.0 - static_cast<double>(id) / static_cast<double>(td));
        usage.core_util_pct[i] = std::clamp(util, 0.0, 100.0);
      }
    }
  }

  // 更新上次采样数据
  last_total_ = current_total;
  last_cores_ = current_cores;
  last_sample_time_ = current_time;

  return usage;
}

CpuTempsInfo CpuStatusCollector::readTemps() const {
  CpuTempsInfo info;

  std::vector<double> temps;
  temps.reserve(thermal_sensors_.size());

  for (const auto& s : thermal_sensors_) {
    std::string line;
    if (!readFileFirstLine(s.temp_path, line)) {
      continue;
    }

    trim_end(line);
    int64_t milli = 0;  // 温度值是整数(单位：毫摄氏度)
    auto [ptr, ec] = std::from_chars(line.data(), line.data() + line.size(), milli);
    if (ec == std::errc{}) {
      temps.push_back(milli / 1000.0);  // 转换为摄氏度
    }
  }

  if (temps.empty()) {
    info.package_temp = 0.0;
    // 若无法读取，temps 留空，由上层决定如何兜底
    return info;
  }

  // 简单策略：取所有温度的平均作为 package_temp
  double sum = 0.0;
  for (double t : temps) sum += t;
  info.package_temp = sum / temps.size();

  // 直接使用实际读取到的温度
  info.temps = temps;

  return info;
}

void CpuStatusCollector::detectThermalSensors() {
  thermal_sensors_.clear();

  const std::string base = "/sys/class/thermal";
  std::error_code ec;
  if (!fs::exists(base, ec)) {
    return;
  }

  for (const auto& entry : fs::directory_iterator(base, ec)) {
    if (ec) break;
    const auto& p = entry.path();
    const std::string name = p.filename().string();
    if (name.find("thermal_zone") == std::string::npos) {
      continue;
    }

    std::string type_path = p.string() + "/type";
    std::string temp_path = p.string() + "/temp";

    std::string type_str;
    if (!readFileFirstLine(type_path, type_str)) {
      continue;
    }

    // 全部小写
    for (auto& ch : type_str) {
      ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }

    ThermalSensorPath sensor;
    sensor.type = type_str;
    sensor.temp_path = temp_path;
    thermal_sensors_.push_back(sensor);
  }
}

CpuFreqInfo CpuStatusCollector::readFreqs() const {
  CpuFreqInfo info;
  if (freq_paths_.empty()) {
    return info;
  }

  const size_t n = freq_paths_.size();
  info.cur_khz.assign(n, 0);
  info.max_khz.assign(n, 0);
  info.min_khz.assign(n, 0);
  info.gov_policy.assign(n, "");

  for (size_t i = 0; i < n; ++i) {
    const auto& paths = freq_paths_[i];
    std::string line;

    // 读取 scaling_cur_freq
    if (readFileFirstLine(paths.cur_freq_path, line)) {
      trim_end(line);
      uint32_t val = 0;
      auto [ptr, ec] = std::from_chars(line.data(), line.data() + line.size(), val);
      if (ec == std::errc{}) {
        info.cur_khz[i] = val;
      }
    }

    // 读取 cpuinfo_max_freq
    line.clear();
    if (readFileFirstLine(paths.max_freq_path, line)) {
      trim_end(line);
      uint32_t val = 0;
      auto [ptr, ec] = std::from_chars(line.data(), line.data() + line.size(), val);
      if (ec == std::errc{}) {
        info.max_khz[i] = val;
      }
    }

    // 读取 cpuinfo_min_freq
    line.clear();
    if (readFileFirstLine(paths.min_freq_path, line)) {
      trim_end(line);
      uint32_t val = 0;
      auto [ptr, ec] = std::from_chars(line.data(), line.data() + line.size(), val);
      if (ec == std::errc{}) {
        info.min_khz[i] = val;
      }
    }

    // 读取 scaling_governor
    line.clear();
    if (readFileFirstLine(paths.gov_path, line)) {
      trim_end(line);
      info.gov_policy[i] = line;
    }
  }

  return info;
}

void CpuStatusCollector::detectFreqPaths() {
  freq_paths_.clear();

  // 以 core_count_ 为主，若未知则尝试遍历几个 cpuX
  size_t max_cores = core_count_;
  if (max_cores == 0) {
    max_cores = 8;  // 简单上限
  }

  for (size_t i = 0; i < max_cores; ++i) {
    std::ostringstream oss;
    oss << "/sys/devices/system/cpu/cpu" << i << "/cpufreq";
    const auto base = oss.str();

    std::error_code ec;
    if (!fs::exists(base, ec)) {
      continue;
    }

    CpuFreqPath fp;
    fp.cur_freq_path = base + "/scaling_cur_freq";
    fp.max_freq_path = base + "/cpuinfo_max_freq";
    fp.min_freq_path = base + "/cpuinfo_min_freq";
    fp.gov_path = base + "/scaling_governor";  // 新增governor路径
    freq_paths_.push_back(fp);
  }
}
