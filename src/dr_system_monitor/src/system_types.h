#pragma once

#include <stdint.h>

#include <chrono>
#include <string>
#include <vector>

// --- Timestamp Types ---

struct TimeStamp {
  int64_t sec = 0;    // seconds since epoch
  uint32_t nsec = 0;  // nanoseconds (0-999999999)

  /// @brief Capture current system clock time
  /// @return TimeStamp representing current time
  static TimeStamp now() {
    auto t = std::chrono::system_clock::now();
    auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(t.time_since_epoch());
    return {static_cast<int64_t>(ns.count() / 1000000000LL), static_cast<uint32_t>(ns.count() % 1000000000LL)};
  }
};

// --- CPU Types ---

struct CpuCoreCounters {
  uint64_t user = 0;
  uint64_t nice = 0;
  uint64_t system = 0;
  uint64_t idle = 0;
  uint64_t iowait = 0;
  uint64_t irq = 0;
  uint64_t softirq = 0;
  uint64_t steal = 0;
  uint64_t guest = 0;
  uint64_t guest_nice = 0;
};

struct CpuFreqInfo {
  std::vector<uint32_t> cur_khz;        // 当前频率 scaling_cur_freq(kHz)
  std::vector<uint32_t> max_khz;        // 硬件最大频率 cpuinfo_max_freq(kHz)
  std::vector<uint32_t> min_khz;        // 硬件最小频率 cpuinfo_min_freq(kHz)
  std::vector<std::string> gov_policy;  // CPU频率调节策略: performance/powersave/ondemand等
};

struct CpuTempsInfo {
  double package_temp = 0.0;  // 摄氏度
  std::vector<double> temps;  // 每核温度(摄氏度)
};

struct CpuUsageInfo {
  double avg_util_pct = 0.0;          // 0~100
  std::vector<double> core_util_pct;  // 0~100
};

struct CpuRaw {
  CpuTempsInfo temps;
  CpuUsageInfo usage;
  CpuFreqInfo freqs;
};

// --- Filesystem Types ---

struct FilesystemStatus {
  std::string mount_point;
  std::string device_path;
  std::string fs_type;
  uint64_t total_bytes = 0;
  uint64_t used_bytes = 0;
  uint64_t available_bytes = 0;
  uint64_t used_inodes = 0;
  uint64_t free_inodes = 0;
  bool is_readonly = false;
};

using FilesystemRaw = std::vector<FilesystemStatus>;

// --- Network Types ---

struct NetworkInterfaceStatus {
  std::string name;
  bool is_up = false;
  uint64_t tx_bytes = 0;
  uint64_t rx_bytes = 0;
  uint64_t tx_packets = 0;
  uint64_t rx_packets = 0;
  uint64_t tx_dropped = 0;
  uint64_t rx_dropped = 0;
  uint64_t tx_errors = 0;
  uint64_t rx_errors = 0;
  uint64_t rx_crc_errors = 0;
  uint64_t rx_missed_errors = 0;  // Hardware missed packets due to buffer shortage

  // Throughput (bytes per second) - calculated between samplings
  uint64_t tx_bytes_per_sec = 0;
  uint64_t rx_bytes_per_sec = 0;
};

using NetworkRaw = std::vector<NetworkInterfaceStatus>;

// --- Directory Types ---

struct DirectoryStatus {
  std::string path;
  uint64_t size_bytes = 0;
};

using DirectoryStatusRaw = std::vector<DirectoryStatus>;

// --- Memory Types ---

struct MemoryStatus {
  uint64_t mem_total_kb = 0;      // MemTotal from /proc/meminfo
  uint64_t mem_available_kb = 0;  // MemAvailable from /proc/meminfo
  uint64_t mem_buffers_kb = 0;    // Buffers from /proc/meminfo
  uint64_t mem_cached_kb = 0;     // Cached from /proc/meminfo (includes SReclaimable)
  uint64_t swap_total_kb = 0;     // SwapTotal from /proc/meminfo
  uint64_t swap_free_kb = 0;      // SwapFree from /proc/meminfo
};

using MemoryRaw = MemoryStatus;

// --- Process Anomaly Detection Thresholds ---

// Default thresholds for anomaly detection (can be configured)
constexpr uint32_t DEFAULT_FD_THRESHOLD = 500;                          // 文件描述符阈值
constexpr uint32_t DEFAULT_THREAD_THRESHOLD = 100;                      // 线程数阈值
constexpr uint64_t DEFAULT_MEMORY_THRESHOLD_KB = 300ULL * 1024 * 1024;  // 内存阈值 (300MB)
constexpr uint64_t DEFAULT_PAGE_FAULT_THRESHOLD = 10000;                // 页面错误阈值
constexpr uint64_t DEFAULT_CTX_SWITCH_THRESHOLD = 10000;                // 上下文切换阈值

// 增量异常检测阈值（每采样周期的增量值）
constexpr uint64_t DEFAULT_DELTA_PAGE_FAULT_THRESHOLD = 1000;  // 每周期页面错误增量阈值 (200次/秒 × 5秒)
constexpr uint64_t DEFAULT_DELTA_CTX_SWITCH_THRESHOLD = 5000;  // 每周期上下文切换增量阈值 (1000次/秒 × 5秒)

// --- Process Types ---

// Process lifecycle states
enum ProcessLifecycle : uint8_t {
  LIFECYCLE_UNKNOWN = 0,  // Unknown/unset
  LIFECYCLE_NEW = 1,      // Newly detected process
  LIFECYCLE_ACTIVE = 2,   // Active process, normally tracked
  LIFECYCLE_DELETED = 3   // Process deleted (state='X', no longer collected)
};

struct ProcessInfo {
  int pid = 0;                            // Process ID
  std::string cmd;                        // Complete command line (from /proc/[pid]/cmdline)
  std::string state;                      // Process state (R/S/D/Z/T/X)
  uint8_t lifecycle = LIFECYCLE_UNKNOWN;  // Process lifecycle state
  uint64_t rss_kb = 0;                    // Resident Set Size in KB
  uint64_t vms_kb = 0;                    // Virtual Memory Size in KB
  uint64_t shm_kb = 0;                    // Shared Memory in KB
  uint64_t anon_kb = 0;                   // Anonymous memory in KB
  uint64_t utime = 0;                     // User mode CPU time (clock ticks)
  uint64_t stime = 0;                     // Kernel mode CPU time (clock ticks)
  double cpu_usage_pct = 0.0;             // CPU usage percentage (0~100), calculated from time delta
  uint64_t start_time_sec = 0;            // Process start time (seconds since epoch, from stat field 22)

  // New fields for enhanced process monitoring
  uint32_t num_threads = 0;  // Number of threads (/proc/[pid]/status Threads)
  uint32_t num_fds = 0;      // Number of open file descriptors (count of /proc/[pid]/fd entries)
  uint32_t processor = 0;    // CPU core last executed on (/proc/[pid]/stat field 39)
  uint64_t read_bytes = 0;   // Actual bytes read (from /proc/[pid]/io)
  uint64_t write_bytes = 0;  // Actual bytes written (from /proc/[pid]/io)
  uint64_t ctx_vol = 0;      // Voluntary context switches count
  uint64_t ctx_invol = 0;    // Non-voluntary context switches count
  uint64_t minflt = 0;       // Minor page faults count (from /proc/[pid]/stat field 10)
  uint64_t majflt = 0;       // Major page faults count (from /proc/[pid]/stat field 12)

  // Delta fields for incremental anomaly detection (internal use only, not serialized to DDS)
  uint64_t delta_minflt = 0;     // Minor page fault delta since last collection
  uint64_t delta_majflt = 0;     // Major page fault delta since last collection
  uint64_t delta_ctx_vol = 0;    // Voluntary context switch delta since last collection
  uint64_t delta_ctx_invol = 0;  // Non-voluntary context switch delta since last collection
};

using ProcessRaw = std::vector<ProcessInfo>;