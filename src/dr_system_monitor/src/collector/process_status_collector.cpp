#include "process_status_collector.h"

#include <dirent.h>
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

extern void trim_end(std::string& s);

enum StatFieldIdx {
  PPID = 0,        // 父进程ID
  PGRP,            // 进程组ID
  SESSION,         // 会话ID
  TTY_NR,          // 终端设备号
  TPGID,           // 前台进程组ID
  FLAGS,           // 进程标志, 5
  MINFLT,          // 次要缺页次数
  CMINFLT,         // 子进程次要缺页次数
  MAJFLT,          // 主要缺页次数
  CMAJFLT,         // 子进程主要缺页次数
  UTIME,           // 用户态CPU时间（ticks）,10
  STIME,           // 内核态CPU时间（ticks）
  CUTIME,          // 子进程用户态CPU时间
  CSTIME,          // 子进程内核态CPU时间
  PRIORITY,        // 进程优先级
  NICE,            // 进程nice值, 15
  NUM_THREADS,     // 线程数
  ITREALVALUE,     // 定时器到期时间
  STARTTIME,       // 进程启动时间（相对于系统启动的ticks）
  PROCESSOR = 35,  // CPU核心编号 (field 39 in /proc/[pid]/stat)
  // 如需扩展其他字段，直接在这加即可
};

ProcessStatusCollector::ProcessStatusCollector() = default;

ProcessRaw ProcessStatusCollector::collect() const {
  ProcessRaw processes;

  DIR* proc_dir = opendir("/proc");
  if (!proc_dir) {
    return processes;
  }

  std::vector<int> current_pids;

  struct dirent* entry;
  while ((entry = readdir(proc_dir)) != nullptr) {
    if (isDigits(entry->d_name)) {
      int pid = atoi(entry->d_name);
      current_pids.push_back(pid);
      ProcessInfo info = readProcessInfo(pid);
      if (!info.cmd.empty()) {
        // Set lifecycle to ACTIVE for all currently running processes
        info.lifecycle = LIFECYCLE_ACTIVE;
        processes.push_back(info);
      }
    }
  }
  closedir(proc_dir);

  // Clean up stale process data
  // Remove entries for processes that no longer exist
  std::vector<int> pids_to_remove;
  for (const auto& [pid, _] : last_process_cpu_time_) {
    if (std::find(current_pids.begin(), current_pids.end(), pid) == current_pids.end()) {
      pids_to_remove.push_back(pid);
    }
  }
  for (int pid : pids_to_remove) {
    last_process_cpu_time_.erase(pid);
  }

  return processes;
}

// Helper to build /proc/[pid]/[file] path
static std::string buildProcPath(int pid, const std::string& file) {
  return "/proc/" + std::to_string(pid) + "/" + file;
}

// Helper: check if a process is a kernel thread
// Kernel threads have no user-space memory (no VmSize line in /proc/[pid]/status)
// This function is for identification only, not used for filtering.
static bool isKernelThread(int pid) {
  std::string path = buildProcPath(pid, "status");
  std::ifstream file(path);
  if (!file.is_open()) {
    return false;
  }
  std::string line;
  while (std::getline(file, line)) {
    if (line.compare(0, 7, "VmSize:") == 0) {
      return false;  // Has virtual memory -> user process
    }
  }
  return true;  // No VmSize line -> kernel thread
}

// Read system boot time (btime) from /proc/stat
// btime is the time at which the system booted, in seconds since the epoch
// Returns 0 if reading fails (e.g., in Docker containers)
static uint64_t readBootTime() {
  std::ifstream file("/proc/stat");
  if (!file.is_open()) {
    return 0;
  }

  std::string line;
  while (std::getline(file, line)) {
    if (line.compare(0, 5, "btime ") == 0) {
      uint64_t btime = 0;
      std::istringstream iss(line.substr(6));
      iss >> btime;
      return btime;
    }
  }
  return 0;
}

// Read system uptime (seconds since boot) from /proc/uptime
// Used as fallback when btime is not available (e.g., in Docker containers)
static double readUptime() {
  std::ifstream file("/proc/uptime");
  if (!file.is_open()) {
    return 0;
  }

  double uptime = 0;
  file >> uptime;
  return uptime;
}

// Get system boot time with dual compatibility strategy (same as htop):
// 1. Primary: read btime from /proc/stat
// 2. Fallback: calculate from current time - uptime if btime fails
static uint64_t getBootTime() {
  // Try primary method: btime from /proc/stat
  uint64_t boot_time = readBootTime();
  if (boot_time > 0) {
    return boot_time;
  }

  // Fallback: calculate from uptime
  double uptime = readUptime();
  if (uptime > 0) {
    // boot_time = current_time - uptime
    time_t now = time(nullptr);
    return static_cast<uint64_t>(now - static_cast<time_t>(uptime));
  }

  return 0;
}

ProcessInfo ProcessStatusCollector::readProcessInfo(int pid) const {
  ProcessInfo info;
  info.pid = pid;

  info.cmd = readCmdlineData(pid);
  if (info.cmd.empty()) {
    // Fallback to comm if cmdline is empty
    info.cmd = readCommData(pid);
  }

  if (info.cmd.empty()) {
    return info;
  }

  readStatusData(pid, info);
  readStatData(pid, info);
  readIoData(pid, info);                     // Read I/O statistics
  info.num_fds = countFileDescriptors(pid);  // Count open file descriptors

  // Calculate CPU usage percentage using differential calculation
  uint64_t current_total_time = info.utime + info.stime;
  TimeStamp current_time = TimeStamp::now();

  auto it = last_process_cpu_time_.find(pid);
  if (it != last_process_cpu_time_.end()) {
    // Not first sample, calculate CPU usage
    uint64_t last_total_time = it->second.first;
    TimeStamp last_time = it->second.second;

    // Calculate time delta in seconds
    double elapsed_sec = (current_time.sec - last_time.sec) + (current_time.nsec - last_time.nsec) / 1e9;

    // Only calculate if sufficient time has passed (>= 100ms)
    if (elapsed_sec >= 0.1) {
      uint64_t cpu_time_delta = current_total_time - last_total_time;
      // Assuming single core, scale to percentage (100 ticks per second on most systems)
      // Adjust based on system clock ticks: typically 100 or 1000 per second
      long ticks_per_second = sysconf(_SC_CLK_TCK);
      if (ticks_per_second > 0) {
        double cpu_usage = (cpu_time_delta * 100.0) / (ticks_per_second * elapsed_sec);
        info.cpu_usage_pct = std::clamp(cpu_usage, 0.0, 100.0);
      }
    }
  }

  // Update state for next sampling
  last_process_cpu_time_[pid] = {current_total_time, current_time};

  return info;
}

std::string ProcessStatusCollector::readCmdlineData(int pid) const {
  std::string path = buildProcPath(pid, "cmdline");
  std::ifstream file(path, std::ios::binary);
  if (!file.is_open()) {
    return "";
  }

  std::string cmdline;
  std::getline(file, cmdline, '\0');  // Read first null-terminated string (executable path)
  return cmdline;
}

std::string ProcessStatusCollector::readCommData(int pid) const {
  std::string path = buildProcPath(pid, "comm");
  std::ifstream file(path);
  if (!file.is_open()) {
    return "";
  }

  std::string name;
  std::getline(file, name);
  trim_end(name);
  return name;
}

void ProcessStatusCollector::readStatusData(int pid, ProcessInfo& info) const {
  std::string path = buildProcPath(pid, "status");
  std::ifstream file(path);
  if (!file.is_open()) {
    return;
  }

  std::string line;
  while (std::getline(file, line)) {
    trim_end(line);

    std::istringstream iss(line);
    std::string key;
    unsigned long value;

    if (iss >> key >> value) {
      if (key == "VmRSS:") {
        info.rss_kb = value;
      } else if (key == "VmSize:") {
        info.vms_kb = value;
      } else if (key == "RssShmem:" || key == "Shmem:") {
        info.shm_kb = value;
      } else if (key == "RssAnon:") {
        info.anon_kb = value;
      } else if (key == "Threads:") {
        info.num_threads = static_cast<uint32_t>(value);
      } else if (key == "voluntary_ctxt_switches:") {
        info.ctx_vol = value;
      } else if (key == "nonvoluntary_ctxt_switches:") {
        info.ctx_invol = value;
      }
    }
  }
}
void ProcessStatusCollector::readStatData(int pid, ProcessInfo& info) const {
  std::string path = buildProcPath(pid, "stat");
  std::ifstream file(path);
  if (!file.is_open()) {
    return;
  }

  std::string line;
  std::getline(file, line);

  // Parse: pid (comm) state ...
  // Find first '(' and ')'
  size_t start = line.find('(');
  size_t end = line.find(')', start);

  if (start == std::string::npos || end == std::string::npos) {
    return;
  }

  // Parse fields after comm: state ppid pgrp session tty_nr tpgid flags minflt cminflt
  // majflt cmajflt utime stime cutime cstime priority nice num_threads itrealvalue starttime
  std::istringstream iss(line.substr(end + 2));

  // 读取并设置state字符
  char state_char;
  if (iss >> state_char) {
    info.state = std::string(1, state_char);
  } else {
    return;  // 读取失败
  }

  // 读取所有数字字段到数组
  std::vector<unsigned long> fields;
  unsigned long val;
  while (iss >> val) {
    fields.push_back(val);
  }

  // 边界检查
  if (fields.size() <= StatFieldIdx::STARTTIME) {
    return;
  }

  info.utime = fields[StatFieldIdx::UTIME];
  info.stime = fields[StatFieldIdx::STIME];

  // 页面错误统计
  info.minflt = fields[StatFieldIdx::MINFLT];  // 次要页面错误
  info.majflt = fields[StatFieldIdx::MAJFLT];  // 主要页面错误

  // Calculate absolute process start time (seconds since epoch)
  long ticks_per_second = sysconf(_SC_CLK_TCK);
  unsigned long starttime = fields[StatFieldIdx::STARTTIME];

  // RCLCPP_INFO(rclcpp::get_logger("process_status_collector"), "PID %d: state=%s starttime=%lu ticks_per_second=%ld",
  //             pid, info.state.c_str(), starttime, ticks_per_second);

  if (ticks_per_second > 0 && starttime > 0) {
    uint64_t boot_time = getBootTime();
    if (boot_time > 0) {
      info.start_time_sec = boot_time + (starttime / ticks_per_second);

      // RCLCPP_INFO(rclcpp::get_logger("process_status_collector"),
      //             "PID %d: starttime_ticks=%lu, ticks=%ld, boot_time=%lu, start_time_sec=%lu", pid, starttime,
      //             ticks_per_second, boot_time, info.start_time_sec);
    }
  }

  // 读取进程最后运行的CPU核心编号 (field 39 in /proc/[pid]/stat)
  if (fields.size() > StatFieldIdx::PROCESSOR) {
    info.processor = static_cast<uint32_t>(fields[StatFieldIdx::PROCESSOR]);
  }
}

uint32_t ProcessStatusCollector::countFileDescriptors(int pid) const {
  std::string path = buildProcPath(pid, "fd");
  DIR* fd_dir = opendir(path.c_str());
  if (!fd_dir) {
    return 0;
  }

  uint32_t count = 0;
  struct dirent* entry;
  while ((entry = readdir(fd_dir)) != nullptr) {
    // Skip . and .. entries
    if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) {
      count++;
    }
  }
  closedir(fd_dir);
  return count;
}

void ProcessStatusCollector::readIoData(int pid, ProcessInfo& info) const {
  std::string path = buildProcPath(pid, "io");
  std::ifstream file(path);
  if (!file.is_open()) {
    return;
  }

  std::string line;
  while (std::getline(file, line)) {
    trim_end(line);

    std::istringstream iss(line);
    std::string key;
    uint64_t value;

    if (iss >> key >> value) {
      if (key == "read_bytes:") {
        info.read_bytes = value;
      } else if (key == "write_bytes:") {
        info.write_bytes = value;
      }
    }
  }
}

bool ProcessStatusCollector::isAnomalous(const ProcessInfo& proc) {
  // Note: Zombie processes (state=="Z") are now handled separately in collectFiltered(),
  // extracted as an independent category alongside NEW and DELETED processes.

  // 文件描述符泄漏检测
  if (proc.num_fds > DEFAULT_FD_THRESHOLD) {
    return true;
  }

  // 线程泄漏检测
  if (proc.num_threads > DEFAULT_THREAD_THRESHOLD) {
    return true;
  }

  // 内存占用过高检测
  if (proc.rss_kb > DEFAULT_MEMORY_THRESHOLD_KB) {
    return true;
  }

  // 页面错误增量过高检测（使用delta值替代累计值，避免长时间运行进程的误报）
  if (proc.delta_minflt + proc.delta_majflt > DEFAULT_DELTA_PAGE_FAULT_THRESHOLD) {
    return true;
  }

  // 上下文切换增量过高检测（使用delta值替代累计值）
  if (proc.delta_ctx_vol + proc.delta_ctx_invol > DEFAULT_DELTA_CTX_SWITCH_THRESHOLD) {
    return true;
  }

  return false;
}

ProcessRaw ProcessStatusCollector::detectAnomalies(const ProcessRaw& processes) {
  ProcessRaw anomalies;
  for (const auto& proc : processes) {
    if (isAnomalous(proc)) {
      anomalies.push_back(proc);
    }
  }
  return anomalies;
}

ProcessRaw ProcessStatusCollector::filterNormalProcesses(const ProcessRaw& processes, int top_n_limit) {
  if (processes.empty()) {
    return {};
  }

  // 复制输入向量以避免修改原始数据
  ProcessRaw processes_copy = processes;

  // 提取CPU使用率最高的进程
  ProcessRaw top_cpu = processes_copy;
  int cpu_limit = std::min(top_n_limit, static_cast<int>(top_cpu.size()));
  std::partial_sort(top_cpu.begin(), top_cpu.begin() + cpu_limit, top_cpu.end(),
                    [](const ProcessInfo& a, const ProcessInfo& b) { return a.cpu_usage_pct > b.cpu_usage_pct; });
  top_cpu.resize(cpu_limit);

  // 提取内存使用量最高的进程
  ProcessRaw top_mem = processes_copy;
  int mem_limit = std::min(top_n_limit, static_cast<int>(top_mem.size()));
  std::partial_sort(top_mem.begin(), top_mem.begin() + mem_limit, top_mem.end(),
                    [](const ProcessInfo& a, const ProcessInfo& b) { return a.rss_kb > b.rss_kb; });
  top_mem.resize(mem_limit);

  // 合并并去重
  std::map<int, ProcessInfo> pid_map;
  for (const auto& p : top_cpu) {
    pid_map[p.pid] = p;
  }
  for (const auto& p : top_mem) {
    pid_map[p.pid] = p;  // 如果PID已存在，后面的会覆盖前面的
  }

  ProcessRaw result;
  for (const auto& [_, p] : pid_map) {
    result.push_back(p);
  }

  return result;
}

ProcessRaw ProcessStatusCollector::mergeResults(const ProcessRaw& anomalies, const ProcessRaw& normals, int max_total) {
  ProcessRaw result;
  std::set<int> seen_pids;

  // 首先添加所有异常进程（优先级最高）
  for (const auto& proc : anomalies) {
    if (result.size() >= static_cast<size_t>(max_total)) {
      break;
    }
    if (seen_pids.find(proc.pid) == seen_pids.end()) {
      result.push_back(proc);
      seen_pids.insert(proc.pid);
    }
  }

  // 然后添加正常进程（资源使用高的）
  for (const auto& proc : normals) {
    if (result.size() >= static_cast<size_t>(max_total)) {
      break;
    }
    if (seen_pids.find(proc.pid) == seen_pids.end()) {
      result.push_back(proc);
      seen_pids.insert(proc.pid);
    }
  }

  return result;
}

bool ProcessStatusCollector::isDigits(std::string_view name) noexcept {
  for (char c : name) {
    if (c < '0' || c > '9') {
      return false;
    }
  }
  return !name.empty();
}

ProcessRaw ProcessStatusCollector::collectFiltered(int top_n_limit) {
  ProcessRaw current = collect();

  if (current.empty()) {
    last_full_snapshot_.clear();
    lifecycle_history_.clear();
    last_accumulated_values_.clear();
    return {};
  }

  // ---- Step 1: Calculate delta values for incremental anomaly detection ----
  for (auto& p : current) {
    auto it = last_accumulated_values_.find(p.pid);
    if (it != last_accumulated_values_.end()) {
      auto& [last_minflt, last_majflt, last_ctx_vol, last_ctx_invol] = it->second;
      p.delta_minflt = (p.minflt >= last_minflt) ? (p.minflt - last_minflt) : 0;
      p.delta_majflt = (p.majflt >= last_majflt) ? (p.majflt - last_majflt) : 0;
      p.delta_ctx_vol = (p.ctx_vol >= last_ctx_vol) ? (p.ctx_vol - last_ctx_vol) : 0;
      p.delta_ctx_invol = (p.ctx_invol >= last_ctx_invol) ? (p.ctx_invol - last_ctx_invol) : 0;
    }
    // else: first collection for this PID, delta values stay 0 (safe default)
    // Update accumulated values cache
    last_accumulated_values_[p.pid] = {p.minflt, p.majflt, p.ctx_vol, p.ctx_invol};
  }

  // ---- Step 2: Detect and mark process lifecycle (NEW/ACTIVE) ----
  // Mark NEW processes (not in history)
  for (auto& p : current) {
    auto history_it = lifecycle_history_.find(p.pid);
    if (history_it == lifecycle_history_.end()) {
      // PID not seen before -> NEW process
      p.lifecycle = LIFECYCLE_NEW;
    } else {
      // PID exists in history
      const auto& [last_name, last_lifecycle] = history_it->second;
      if (p.cmd != last_name) {
        // PID reused by different process -> NEW process
        p.lifecycle = LIFECYCLE_NEW;
      } else {
        // Same process continuing -> ACTIVE
        p.lifecycle = LIFECYCLE_ACTIVE;
      }
    }
  }

  // Mark DELETED processes (in history but not in current)
  // Generate a snapshot for deleted processes with state='X'
  std::set<int> current_pids;
  for (const auto& p : current) {
    current_pids.insert(p.pid);
  }

  // ---- Step 3: Detect DELETED processes (in history but not in current) ----
  ProcessRaw deleted_procs;
  for (const auto& [pid, name_lifecycle] : lifecycle_history_) {
    if (current_pids.find(pid) == current_pids.end()) {
      // This PID was tracked but no longer exists
      // Find the last process info from snapshot
      ProcessInfo deleted_proc;
      for (const auto& snap : last_full_snapshot_) {
        if (snap.pid == pid) {
          deleted_proc = snap;
          break;
        }
      }
      if (!deleted_proc.cmd.empty()) {
        deleted_proc.state = "X";  // Mark as dead
        deleted_proc.lifecycle = LIFECYCLE_DELETED;
        // Add to result for caller to publish
        deleted_procs.push_back(deleted_proc);
      }
      // Clean up accumulated values for deleted processes
      last_accumulated_values_.erase(pid);
    }
  }

  // ---- Step 4: Separate processes by category ----
  // NEW -> keep all, ZOMBIE -> keep all, ACTIVE -> enter filtering
  ProcessRaw new_procs;
  ProcessRaw zombie_procs;
  ProcessRaw active_procs;

  for (const auto& p : current) {
    if (p.lifecycle == LIFECYCLE_NEW) {
      new_procs.push_back(p);
    } else if (p.state == "Z") {
      // Zombie processes are extracted separately, at the same level as NEW/DELETED
      zombie_procs.push_back(p);
    } else {
      active_procs.push_back(p);
    }
  }

  // ---- Step 5: Filter ACTIVE processes ----
  // 5a. Anomaly detection (using delta values for page faults and context switches)
  ProcessRaw anomalies = detectAnomalies(active_procs);
  // 5b. Resource TopN ranking (kernel threads participate equally)
  ProcessRaw normals = filterNormalProcesses(active_procs, top_n_limit);
  // 5c. Merge and deduplicate, limit to top_n_limit
  ProcessRaw filtered_active = mergeResults(anomalies, normals, top_n_limit);

  // ---- Step 6: Assemble final result ----
  // Result = NEW (all) + DELETED (all) + ZOMBIE (all) + filtered ACTIVE (top N)
  ProcessRaw result;
  result.insert(result.end(), new_procs.begin(), new_procs.end());
  result.insert(result.end(), deleted_procs.begin(), deleted_procs.end());
  result.insert(result.end(), zombie_procs.begin(), zombie_procs.end());
  result.insert(result.end(), filtered_active.begin(), filtered_active.end());

  // ---- Step 7: Update state caches ----
  lifecycle_history_.clear();
  for (const auto& p : current) {
    lifecycle_history_[p.pid] = std::make_pair(p.cmd, p.lifecycle);
  }
  last_full_snapshot_ = current;
  // Note: last_accumulated_values_ was already updated in Step 1,
  // and deleted entries were cleaned in Step 3.

  return result;
}
