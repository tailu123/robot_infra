#pragma once

#include "system_types.h"

/**
 * @brief Memory status collector for Linux systems
 * Reads from /proc/meminfo to get memory statistics
 */
class MemoryStatusCollector {
 public:
  MemoryStatusCollector();
  ~MemoryStatusCollector() = default;

  /**
   * @brief Collect current memory status
   * @return MemoryRaw containing memory statistics
   */
  MemoryRaw collect() const;

 private:
  /**
   * @brief Read memory information from /proc/meminfo
   * @return MemoryStatus with current values
   */
  MemoryStatus readMeminfo() const;
};
