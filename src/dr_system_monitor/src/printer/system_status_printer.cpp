#include "system_status_printer.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

//(Markdown 表格格式)

namespace {

std::string getTimeString(int64_t sec, uint32_t nsec) {
  std::ostringstream oss;
  oss << std::fixed << std::setprecision(6);
  double timestamp = static_cast<double>(sec) + static_cast<double>(nsec) / 1e9;
  oss << timestamp;
  return oss.str();
}

// 转义 Markdown 表格分隔符 '|'
// 防止字段值中的 '|' 破坏表格结构
inline std::string escapePipe(const std::string& s) {
  std::string result;
  result.reserve(s.size() + 4);
  for (char c : s) {
    if (c == '|') {
      result += "\\|";
    } else {
      result += c;
    }
  }
  return result;
}

// 连续相同值合并 (Run-Length Encoding)
// "a,a,a,b,b,c" → "a(x3),b(x2),c"
// 非连续重复保留原样："a,b,a" → "a,b,a"
inline std::string mergeDup(const std::vector<std::string>& values) {
  if (values.empty()) {
    return "";
  }
  if (values.size() == 1) {
    return values[0];
  }

  std::ostringstream oss;
  size_t count = 1;

  for (size_t i = 1; i < values.size(); ++i) {
    if (values[i] == values[i - 1]) {
      ++count;
    } else {
      // 输出前一个值及其计数
      oss << values[i - 1];
      if (count > 1) {
        oss << "(x" << count << ")";
      }
      if (i < values.size() - 1) {
        oss << ",";
      }
      count = 1;
    }
  }

  // 输出最后一个值及其计数
  oss << values.back();
  if (count > 1) {
    oss << "(x" << count << ")";
  }

  return oss.str();
}

// uint32_t 数组版本：先转换再合并
// divisor 用于单位转换（如 kHz → MHz 时 divisor=1000）
inline std::string mergeU32(const std::vector<uint32_t>& values, uint32_t divisor = 1) {
  if (values.empty()) {
    return "";
  }

  std::vector<std::string> str_values;
  str_values.reserve(values.size());
  for (uint32_t v : values) {
    str_values.push_back(std::to_string(v / divisor));
  }

  return mergeDup(str_values);
}

}  // namespace

std::vector<std::string> SystemStatusPrinter::format(const CPUStatus& msg) const {
  std::vector<std::string> lines;
  std::stringstream ss;

  // Line 1: separator with timestamp
  ss << "-------------------- CPU.msg (Time: " << getTimeString(msg.timestamp().sec(), msg.timestamp().nanosec())
     << ") --------------------";
  lines.push_back(ss.str());
  ss.str("");

  // Line 2: header (Markdown table)
  ss << "| SocID | PkgTemp(C) | AvgUtil(%) | Cores | Temps(C) | Util(%) | CurFreq(MHz) | Governor |";
  lines.push_back(ss.str());
  ss.str("");

  // Line 3: separator
  ss << "|-------|------------|------------|-------|----------|---------|-------------|----------|";
  lines.push_back(ss.str());
  ss.str("");

  // Line 4: data
  ss << std::fixed << std::setprecision(1);
  ss << "| " << msg.soc_id();
  ss << " | " << msg.package_temp();
  ss << " | " << msg.avg_util();
  ss << " | " << msg.util().size();

  // Print temps array
  std::string temp = "-";
  std::ostringstream temp_oss;
  if (!msg.temps().empty()) {
    for (size_t i = 0; i < msg.temps().size(); ++i) {
      if (i > 0) temp_oss << ",";
      temp_oss << int(msg.temps()[i]);
    }
    temp = temp_oss.str();
  }
  ss << " | " << temp;

  // Print util array
  temp = "-";
  temp_oss.str("");
  if (!msg.util().empty()) {
    for (size_t i = 0; i < msg.util().size(); ++i) {
      if (i > 0) temp_oss << ",";
      temp_oss << (msg.util()[i]);
    }
    temp = temp_oss.str();
  }
  ss << " | " << temp;

  // Print cur_freq_khz array (convert to MHz) - 使用连续相同合并
  temp = "-";
  if (!msg.cur_freq_khz().empty()) {
    temp = mergeU32(msg.cur_freq_khz(), 1000);  // kHz → MHz
  }
  ss << " | " << temp;

  // Print governor policy - 使用连续相同合并
  temp = "-";
  if (!msg.gov_policy().empty()) {
    temp = mergeDup(msg.gov_policy());
  }
  ss << " | " << temp << " |";

  lines.push_back(ss.str());

  return lines;
}

std::vector<std::string> SystemStatusPrinter::format(const FileSystemStatus& msg) const {
  std::vector<std::string> lines;
  std::stringstream ss;

  double total_mb = msg.total_bytes() / (1024.0 * 1024.0);
  double used_mb = msg.used_bytes() / (1024.0 * 1024.0);
  double used_pct = (msg.total_bytes() > 0) ? (100.0 * msg.used_bytes() / msg.total_bytes()) : 0.0;

  // Markdown 表格格式
  ss << std::fixed << std::setprecision(2);
  ss << "| " << msg.mount_point();
  ss << " | " << used_mb;
  ss << " | " << total_mb;
  ss << " | " << used_pct;
  ss << " | " << msg.fs_type();
  ss << " | " << msg.used_inodes();
  ss << " | " << msg.free_inodes();
  ss << " | " << (msg.is_readonly() ? "YES" : "NO");
  ss << " | " << msg.device_path() << " |";

  lines.push_back(ss.str());

  return lines;
}

std::vector<std::string> SystemStatusPrinter::format(const std::vector<FileSystemStatus>& msgs) const {
  std::vector<std::string> lines;

  if (msgs.empty()) {
    return lines;
  }

  std::stringstream ss;

  // Line 1: separator with timestamp and soc_id
  ss << "-------------------- FileSystem.msg (Time: "
     << getTimeString(msgs[0].timestamp().sec(), msgs[0].timestamp().nanosec()) << ", SocID: " << msgs[0].soc_id()
     << ") --------------------";
  lines.push_back(ss.str());
  ss.str("");

  // Line 2: header (Markdown table)
  ss << "| MountPoint | Used(MB) | Total(MB) | Usage% | FSType | TInodes | UInodes | RO | DevicePath |";
  lines.push_back(ss.str());
  ss.str("");

  // Line 3: separator
  ss << "|------------|----------|-----------|--------|--------|---------|---------|----|------------|";
  lines.push_back(ss.str());
  ss.str("");

  // Lines 4+: data
  for (const auto& msg : msgs) {
    auto data_lines = format(msg);
    if (!data_lines.empty()) {
      lines.push_back(data_lines[0]);
    }
  }

  return lines;
}

std::vector<std::string> SystemStatusPrinter::format(const NetworkStatus& msg) const {
  std::vector<std::string> lines;
  std::stringstream ss;

  double tx_mb_s = msg.tx_bytes_per_sec() / (1024.0 * 1024.0);
  double rx_mb_s = msg.rx_bytes_per_sec() / (1024.0 * 1024.0);

  // Markdown 表格格式
  ss << std::fixed << std::setprecision(2);
  ss << "| " << msg.iface();
  ss << " | " << (msg.is_up() ? "UP" : "DOWN");
  ss << " | " << tx_mb_s;
  ss << " | " << rx_mb_s;
  ss << " | " << msg.tx_packets();
  ss << " | " << msg.rx_packets();
  ss << " | " << msg.tx_dropped();
  ss << " | " << msg.rx_dropped();
  ss << " | " << msg.tx_errors();
  ss << " | " << msg.rx_errors();
  ss << " | " << msg.rx_crc_errors();
  ss << " | " << msg.rx_missed_errors() << " |";

  lines.push_back(ss.str());

  return lines;
}

std::vector<std::string> SystemStatusPrinter::format(const std::vector<NetworkStatus>& msgs) const {
  std::vector<std::string> lines;

  if (msgs.empty()) {
    return lines;
  }

  std::stringstream ss;

  // Line 1: separator with timestamp and soc_id
  ss << "-------------------- Network.msg (Time: "
     << getTimeString(msgs[0].timestamp().sec(), msgs[0].timestamp().nanosec()) << ", SocID: " << msgs[0].soc_id()
     << ") --------------------";
  lines.push_back(ss.str());
  ss.str("");

  // Line 2: header (Markdown table)
  ss << "| Interface | Status | TX(MB/s) | RX(MB/s) | TXPkts | RXPkts | TXDrop | RXDrop | TXErr | RXErr | CRCErr | "
        "MissedErr |";
  lines.push_back(ss.str());
  ss.str("");

  // Line 3: separator
  ss << "|-----------|--------|----------|----------|--------|--------|--------|--------|-------|-------|--------|-----"
        "------|";
  lines.push_back(ss.str());
  ss.str("");

  // Lines 4+: data
  for (const auto& msg : msgs) {
    auto data_lines = format(msg);
    if (!data_lines.empty()) {
      lines.push_back(data_lines[0]);
    }
  }

  return lines;
}

std::vector<std::string> SystemStatusPrinter::format(const MemoryStatus& msg) const {
  std::vector<std::string> lines;
  std::stringstream ss;

  // Line 1: separator with timestamp
  ss << "-------------------- Memory.msg (Time: " << getTimeString(msg.timestamp().sec(), msg.timestamp().nanosec())
     << ") --------------------";
  lines.push_back(ss.str());
  ss.str("");

  // Line 2: header (Markdown table)
  ss << "| SocID | Total(MB) | Avail(MB) | Used(%) | Cache(MB) | Buffers(MB) | SwapTot(MB) | SwapFree(MB) | Swap(%) |";
  lines.push_back(ss.str());
  ss.str("");

  // Line 3: separator
  ss << "|-------|-----------|-----------|---------|-----------|-------------|-------------|--------------|---------|";
  lines.push_back(ss.str());
  ss.str("");

  // Line 4: data (Markdown table)
  double total_mb = msg.mem_total_kb() / 1024.0;
  double avail_mb = msg.mem_available_kb() / 1024.0;
  double cached_mb = msg.mem_cached_kb() / 1024.0;
  double buffers_mb = msg.mem_buffers_kb() / 1024.0;
  double swap_total_mb = msg.swap_total_kb() / 1024.0;
  double swap_free_mb = msg.swap_free_kb() / 1024.0;
  double used_pct =
      (msg.mem_total_kb() > 0) ? (100.0 * (msg.mem_total_kb() - msg.mem_available_kb()) / msg.mem_total_kb()) : 0.0;
  double swap_used_pct =
      (msg.swap_total_kb() > 0) ? (100.0 * (msg.swap_total_kb() - msg.swap_free_kb()) / msg.swap_total_kb()) : 0.0;

  ss << std::fixed << std::setprecision(2);
  ss << "| " << msg.soc_id();
  ss << " | " << total_mb;
  ss << " | " << avail_mb;
  ss << " | " << used_pct;
  ss << " | " << cached_mb;
  ss << " | " << buffers_mb;
  ss << " | " << swap_total_mb;
  ss << " | " << swap_free_mb;
  ss << " | " << swap_used_pct << " |";

  lines.push_back(ss.str());

  return lines;
}

std::vector<std::string> SystemStatusPrinter::format(const ProcessStatus& msg) const {
  std::vector<std::string> lines;
  std::stringstream ss;

  double rss_mb = msg.rss_kb() / 1024.0;

  // Lifecycle state mapping
  std::string lifecycle_str;
  switch (msg.lifecycle()) {
    case 0:
      lifecycle_str = "UNK";  // UNKNOWN
      break;
    case 1:
      lifecycle_str = "NEW";  // NEW
      break;
    case 2:
      lifecycle_str = "ACT";  // ACTIVE
      break;
    case 3:
      lifecycle_str = "DEL";  // DELETED
      break;
    default:
      lifecycle_str = "INV";  // INVALID
      break;
  }

  double vms_mb = msg.vms_kb() / 1024.0;

  // Format start time as human-readable string
  char start_time_str[64] = {0};
  if (msg.start_time_sec() > 0) {
    time_t start_t = static_cast<time_t>(msg.start_time_sec());
    struct tm* tm_info = localtime(&start_t);
    strftime(start_time_str, sizeof(start_time_str), "%Y-%m-%d %H:%M:%S", tm_info);
  } else {
    snprintf(start_time_str, sizeof(start_time_str), "no");
  }

  // Markdown 表格格式
  ss << std::fixed << std::setprecision(1);
  ss << "| " << msg.pid();
  ss << " | " << msg.state();
  ss << " | " << lifecycle_str;
  ss << " | " << rss_mb;
  ss << " | " << vms_mb;
  ss << " | " << (msg.shm_kb() / 1024.0);
  ss << " | " << (msg.anon_kb() / 1024.0);
  ss << " | " << msg.cpu_usage_pct();
  ss << " | " << msg.utime();
  ss << " | " << msg.stime();
  ss << " | " << start_time_str;
  ss << std::setprecision(0);
  ss << " | " << msg.num_threads();
  ss << " | " << msg.num_fds();
  ss << " | " << msg.read_bytes();
  ss << " | " << msg.write_bytes();
  ss << " | " << msg.ctx_vol();
  ss << " | " << msg.ctx_invol();
  ss << " | " << msg.minflt();
  ss << " | " << msg.majflt();
  ss << " | " << escapePipe(msg.cmd()) << " |";

  lines.push_back(ss.str());

  return lines;
}

std::vector<std::string> SystemStatusPrinter::format(const std::vector<ProcessStatus>& msgs) const {
  std::vector<std::string> lines;

  if (msgs.empty()) {
    return lines;
  }

  std::stringstream ss;

  // Line 1: separator with timestamp, soc_id and count
  ss << "-------------------- Process.msg (Time: "
     << getTimeString(msgs[0].timestamp().sec(), msgs[0].timestamp().nanosec()) << ", SocID: " << msgs[0].soc_id()
     << ", Count: " << msgs.size() << ") --------------------";
  lines.push_back(ss.str());
  ss.str("");
  ss.clear();

  // Line 2: header (Markdown table)
  ss << "| PID | State | Life | RSS(MB) | VMS(MB) | SHM(MB) | Anon(MB) | CPU(%) | UTime | STime | StartTime | Threads "
        "| FDs | ReadBytes | WriteBytes | CtxVol | CtxInvol | MinFlt | MajFlt | Cmd |";
  lines.push_back(ss.str());
  ss.str("");

  // Line 3: separator
  ss << "|-----|-------|------|---------|---------|---------|----------|--------|-------|-------|-----------|---------"
        "|-----|-----------|------------|--------|----------|--------|--------|-----|";
  lines.push_back(ss.str());
  ss.str("");

  // Lines 4+: data
  for (const auto& msg : msgs) {
    auto data_lines = format(msg);
    if (!data_lines.empty()) {
      lines.push_back(data_lines[0]);
    }
  }

  return lines;
}

std::vector<std::string> SystemStatusPrinter::dumpProcessesByCore(const CPUStatus& cpu_msg,
                                                                  const std::vector<ProcessInfo>& processes) const {
  std::vector<std::string> lines;

  if (processes.empty()) return lines;

  const auto& utils = cpu_msg.util();
  const auto& temps = cpu_msg.temps();
  const auto& freqs = cpu_msg.cur_freq_khz();
  const auto& govs = cpu_msg.gov_policy();
  size_t num_cores = utils.size();
  if (num_cores == 0) return lines;

  // 按 processor 分组
  std::vector<std::vector<const ProcessInfo*>> core_procs(num_cores);
  for (const auto& p : processes) {
    if (p.processor < num_cores) {
      core_procs[p.processor].push_back(&p);
    }
  }

  // ---- Per-core utilization table ----
  lines.push_back("--- Per-Core Utilization ---");
  lines.push_back("| Core | Util(%) | Temp(C) | Freq(MHz) | Governor |");
  lines.push_back("|------|---------|---------|-----------|----------|");

  for (size_t i = 0; i < num_cores; ++i) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1);
    oss << "| " << i;
    oss << " | " << utils[i];
    if (i < temps.size())
      oss << " | " << int(temps[i]);
    else
      oss << " | -";
    if (i < freqs.size())
      oss << " | " << (freqs[i] / 1000);
    else
      oss << " | -";
    if (i < govs.size())
      oss << " | " << govs[i];
    else
      oss << " | -";
    oss << " |";
    lines.push_back(oss.str());
  }

  // ---- Per-core process details for cores with util > 50% ----
  for (size_t i = 0; i < num_cores; ++i) {
    if (utils[i] <= 50) continue;

    auto& procs = core_procs[i];
    if (procs.empty()) continue;

    std::sort(procs.begin(), procs.end(),
              [](const ProcessInfo* a, const ProcessInfo* b) { return a->cpu_usage_pct > b->cpu_usage_pct; });

    std::vector<const ProcessInfo*> filtered;
    for (auto* p : procs) {
      if (p->cpu_usage_pct >= 1.0) {
        filtered.push_back(p);
      }
    }

    if (filtered.empty()) continue;

    lines.push_back("--- Processes on Core " + std::to_string(i) + " (CPU > 1%) ---");
    lines.push_back("| PID | CPU(%) | RSS(MB) | State | Threads | Cmd |");
    lines.push_back("|-----|--------|---------|-------|---------|-----|");

    for (auto* p : filtered) {
      std::ostringstream oss;
      oss << std::fixed << std::setprecision(1);
      oss << "| " << p->pid;
      oss << " | " << p->cpu_usage_pct;
      oss << " | " << (p->rss_kb / 1024.0);
      oss << " | " << p->state;
      oss << " | " << p->num_threads;
      oss << " | " << p->cmd << " |";
      lines.push_back(oss.str());
    }
  }

  return lines;
}

std::vector<std::string> SystemStatusPrinter::dumpProcessesByMemory(const std::vector<ProcessInfo>& processes) const {
  std::vector<std::string> lines;

  if (processes.empty()) return lines;

  // 过滤 RSS > 50MB 的进程
  constexpr uint32_t kMinRssKb = 50 * 1024;  // 50MB
  std::vector<const ProcessInfo*> filtered;
  for (const auto& p : processes) {
    if (p.rss_kb > kMinRssKb) {
      filtered.push_back(&p);
    }
  }

  if (filtered.empty()) return lines;

  // 按 rss_kb 降序排序
  std::sort(filtered.begin(), filtered.end(),
            [](const ProcessInfo* a, const ProcessInfo* b) { return a->rss_kb > b->rss_kb; });

  // 取前 Top 20
  constexpr size_t kTopN = 20;
  if (filtered.size() > kTopN) {
    filtered.resize(kTopN);
  }

  lines.push_back("--- Memory Top Processes (RSS > 50MB, Top 20) ---");
  lines.push_back("| PID  | RSS(MB) | Anon(MB) | State | Cmd |");
  lines.push_back("|------|---------|----------|-------|------|");

  for (auto* p : filtered) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1);
    oss << "| " << p->pid;
    oss << " | " << (p->rss_kb / 1024.0);
    oss << " | " << (p->anon_kb / 1024.0);
    oss << " | " << p->state;
    oss << " | " << p->cmd << " |";
    lines.push_back(oss.str());
  }

  return lines;
}
