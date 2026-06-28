#include "system_status_mapper.h"

#include <algorithm>
#include <cmath>

namespace {

double clampTemp(double t) {
  if (t < -50.0) t = -50.0;
  if (t > 150.0) t = 150.0;
  return t;
}

double clampUtil(double u) {
  if (u < 0.0) u = 0.0;
  if (u > 100.0) u = 100.0;
  return u;
}

}  // namespace

SystemStatusMapper::CPUStatus SystemStatusMapper::mapCpu(const std::string& res_id, const TimeStamp& ts,
                                                         const CpuRaw& raw) const {
  CPUStatus out;
  out.timestamp().sec(ts.sec);
  out.timestamp().nanosec(ts.nsec);
  out.soc_id(res_id);

  int32_t pkg = static_cast<int32_t>(std::lround(clampTemp(raw.temps.package_temp)));
  out.package_temp(pkg);

  out.temps().clear();
  if (!raw.temps.temps.empty()) {
    for (double t : raw.temps.temps) {
      int32_t v = static_cast<int32_t>(std::lround(clampTemp(t)));
      out.temps().push_back(v);
    }
  } else {
    out.temps().push_back(pkg);
  }

  uint16_t avg = static_cast<uint16_t>(std::lround(clampUtil(raw.usage.avg_util_pct)));
  out.avg_util(avg);

  out.util().clear();
  for (double u : raw.usage.core_util_pct) {
    uint16_t v = static_cast<uint16_t>(std::lround(clampUtil(u)));
    out.util().push_back(v);
  }

  out.cur_freq_khz().clear();
  out.hw_max_freq_khz().clear();
  out.hw_min_freq_khz().clear();
  out.gov_policy().clear();

  const auto n = raw.freqs.cur_khz.size();
  for (size_t i = 0; i < n; ++i) {
    out.cur_freq_khz().push_back(raw.freqs.cur_khz[i]);
    out.hw_max_freq_khz().push_back(raw.freqs.max_khz[i]);
    out.hw_min_freq_khz().push_back(raw.freqs.min_khz[i]);
    if (i < raw.freqs.gov_policy.size()) {
      out.gov_policy().push_back(raw.freqs.gov_policy[i]);
    } else {
      out.gov_policy().push_back("unknown");
    }
  }

  return out;
}

SystemStatusMapper::MemoryStatus SystemStatusMapper::mapMemory(const std::string& res_id, const TimeStamp& ts,
                                                               const MemoryRaw& raw) const {
  MemoryStatus out;
  out.timestamp().sec(ts.sec);
  out.timestamp().nanosec(ts.nsec);
  out.soc_id(res_id);
  out.mem_total_kb(raw.mem_total_kb);
  out.mem_available_kb(raw.mem_available_kb);
  out.mem_buffers_kb(raw.mem_buffers_kb);
  out.mem_cached_kb(raw.mem_cached_kb);
  out.swap_total_kb(raw.swap_total_kb);
  out.swap_free_kb(raw.swap_free_kb);
  return out;
}

std::vector<SystemStatusMapper::FSStatus> SystemStatusMapper::mapFilesystem(const std::string& res_id,
                                                                            const TimeStamp& ts,
                                                                            const FilesystemRaw& raw) const {
  std::vector<FSStatus> outs;
  for (const auto& fs : raw) {
    FSStatus msg;
    msg.timestamp().sec(ts.sec);
    msg.timestamp().nanosec(ts.nsec);
    msg.soc_id(res_id);
    msg.mount_point(fs.mount_point);
    msg.device_path(fs.device_path);
    msg.fs_type(fs.fs_type);
    msg.total_bytes(fs.total_bytes);
    msg.used_bytes(fs.used_bytes);
    msg.available_bytes(fs.available_bytes);
    msg.used_inodes(fs.used_inodes);
    msg.free_inodes(fs.free_inodes);
    msg.is_readonly(fs.is_readonly);
    outs.push_back(msg);
  }
  return outs;
}

std::vector<SystemStatusMapper::NetworkStatus> SystemStatusMapper::mapNetwork(const std::string& res_id,
                                                                              const TimeStamp& ts,
                                                                              const NetworkRaw& raw) const {
  std::vector<NetworkStatus> outs;
  for (const auto& iface : raw) {
    NetworkStatus msg;
    msg.timestamp().sec(ts.sec);
    msg.timestamp().nanosec(ts.nsec);
    msg.soc_id(res_id);
    msg.iface(iface.name);
    msg.is_up(iface.is_up);
    msg.tx_bytes_per_sec(iface.tx_bytes_per_sec);
    msg.rx_bytes_per_sec(iface.rx_bytes_per_sec);
    msg.tx_packets(iface.tx_packets);
    msg.rx_packets(iface.rx_packets);
    msg.tx_dropped(iface.tx_dropped);
    msg.rx_dropped(iface.rx_dropped);
    msg.tx_errors(iface.tx_errors);
    msg.rx_errors(iface.rx_errors);
    msg.rx_crc_errors(iface.rx_crc_errors);
    msg.rx_missed_errors(iface.rx_missed_errors);
    outs.push_back(msg);
  }
  return outs;
}

std::vector<SystemStatusMapper::ProcessStatus> SystemStatusMapper::mapProcess(const std::string& res_id,
                                                                              const TimeStamp& ts,
                                                                              const ProcessRaw& raw) const {
  std::vector<ProcessStatus> outs;
  for (const auto& proc : raw) {
    ProcessStatus msg;
    msg.timestamp().sec(ts.sec);
    msg.timestamp().nanosec(ts.nsec);
    msg.soc_id(res_id);
    msg.pid(proc.pid);
    msg.cmd(proc.cmd + " @cpu" + std::to_string(proc.processor));
    msg.state(proc.state);
    msg.lifecycle(proc.lifecycle);
    msg.rss_kb(proc.rss_kb);
    msg.vms_kb(proc.vms_kb);
    msg.shm_kb(proc.shm_kb);
    msg.anon_kb(proc.anon_kb);
    msg.utime(proc.utime);
    msg.stime(proc.stime);
    msg.cpu_usage_pct(static_cast<float>(proc.cpu_usage_pct));
    msg.start_time_sec(proc.start_time_sec);

    msg.num_threads(proc.num_threads);
    msg.num_fds(proc.num_fds);
    msg.read_bytes(proc.read_bytes);
    msg.write_bytes(proc.write_bytes);
    msg.ctx_vol(proc.ctx_vol);
    msg.ctx_invol(proc.ctx_invol);
    msg.minflt(proc.minflt);
    msg.majflt(proc.majflt);
    outs.push_back(msg);
  }
  return outs;
}
