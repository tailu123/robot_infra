#pragma once

#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "system_types.h"

/**
 * @brief Process status collector for Linux systems
 * Reads from /proc/[pid]/status and /proc/[pid]/stat to get process information
 * Supports filtered collection with TopN processes and delta detection
 */
class ProcessStatusCollector {
#ifdef BUILD_TESTING
  friend class ProcessStatusCollectorTest;
#endif
 public:
  ProcessStatusCollector();
  ~ProcessStatusCollector() = default;

  /**
   * @brief Collect all process statuses (full data, no filtering)
   * @return ProcessRaw containing all process information
   */
  ProcessRaw collect() const;

  /**
   * @brief Collect and filter process data in one call
   * - Extracts top N processes by CPU usage
   * - Extracts top N processes by memory usage
   * - Merges and deduplicates by PID
   * - Marks process lifecycle via lifecycle field (NEW/ACTIVE/DELETED)
   * @param top_n_limit Max processes per metric (default: 10), result ≤ 2*N after dedup
   * @return ProcessRaw with filtered processes, lifecycle indicates NEW/ACTIVE/DELETED
   */
  ProcessRaw collectFiltered(int top_n_limit = 10);

 private:
  /**
   * @brief Read a single process status
   * @param pid Process ID
   * @return ProcessInfo with process details
   */
  ProcessInfo readProcessInfo(int pid) const;

 private:
  /**
   * @brief Read process I/O statistics from /proc/[pid]/io
   * @param pid Process ID
   * @param info Reference to ProcessInfo to populate
   */
  void readIoData(int pid, ProcessInfo& info) const;

  /**
   * @brief Count open file descriptors for a process
   * @param pid Process ID
   * @return Number of open file descriptors
   */
  uint32_t countFileDescriptors(int pid) const;

  /**
   * @brief Read process command line from /proc/[pid]/cmdline
   * @param pid Process ID
   * @return Complete command line or empty if failed
   */
  std::string readCmdlineData(int pid) const;

  /**
   * @brief Read process name from /proc/[pid]/comm
   * @param pid Process ID
   * @return Process name or empty if failed
   */
  std::string readCommData(int pid) const;

  /**
   * @brief Read process memory info from /proc/[pid]/status
   * @param pid Process ID
   * @param info ProcessInfo to fill
   */
  void readStatusData(int pid, ProcessInfo& info) const;

  /**
   * @brief Read process state and CPU timing info from /proc/[pid]/stat
   * Combined read to avoid opening the same file twice
   * @param pid Process ID
   * @param info ProcessInfo to fill with state, utime, stime, start_time_sec
   */
  void readStatData(int pid, ProcessInfo& info) const;

  /**
   * @brief Check if name contains only ASCII digits (0-9)
   * @param name String view to check
   * @return true if all characters are digits, false if empty or contains non-digits
   */
  static bool isDigits(std::string_view name) noexcept;

  /**
   * @brief Detect if a process is anomalous based on various metrics
   * @param proc ProcessInfo to check
   * @return true if process shows abnormal behavior
   */
  static bool isAnomalous(const ProcessInfo& proc);

  /**
   * @brief Detect anomalies in a collection of processes
   * @param processes Vector of ProcessInfo to analyze
   * @return Vector containing only anomalous processes
   */
  static ProcessRaw detectAnomalies(const ProcessRaw& processes);

  /**
   * @brief Filter normal processes by CPU and memory usage (TopN)
   * @param processes Vector of ProcessInfo to filter
   * @param top_n_limit Maximum number of processes to return
   * @return Vector containing top processes by resource usage
   */
  static ProcessRaw filterNormalProcesses(const ProcessRaw& processes, int top_n_limit);

  /**
   * @brief Merge anomaly and normal process collections with deduplication
   * @param anomalies Vector of anomalous processes (priority)
   * @param normals Vector of normal processes (resource-heavy)
   * @param max_total Maximum total processes to return
   * @return Merged vector with anomalies first, then normals, deduplicated by PID
   */
  static ProcessRaw mergeResults(const ProcessRaw& anomalies, const ProcessRaw& normals, int max_total = 50);

 private:
  // CPU usage differential calculation state: PID -> (utime+stime, timestamp)
  mutable std::map<int, std::pair<uint64_t, TimeStamp>> last_process_cpu_time_;

  // Process lifecycle tracking: PID -> (name, lifecycle)
  // Used to detect NEW and DELETED processes
  mutable std::map<int, std::pair<std::string, uint8_t>> lifecycle_history_;

  // Process snapshot for delta detection: PID -> ProcessInfo
  mutable std::vector<ProcessInfo> last_full_snapshot_;

  // Accumulated values for incremental delta calculation
  // PID -> (minflt, majflt, ctx_vol, ctx_invol)
  mutable std::map<int, std::tuple<uint64_t, uint64_t, uint64_t, uint64_t>> last_accumulated_values_;
};