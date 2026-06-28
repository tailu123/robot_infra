#include "memory_status_collector.h"

#include <fstream>
#include <sstream>
#include <string>

extern void trim_end(std::string& s);

MemoryStatusCollector::MemoryStatusCollector() = default;

MemoryRaw MemoryStatusCollector::collect() const { return readMeminfo(); }

MemoryStatus MemoryStatusCollector::readMeminfo() const {
  MemoryStatus status;

  std::ifstream ifs("/proc/meminfo");
  if (!ifs.is_open()) {
    return status;  // Return default (all zeros) if unable to read
  }

  std::string line;
  while (std::getline(ifs, line)) {
    trim_end(line);

    // Parse lines like "MemTotal:        8167848 kB"
    std::istringstream iss(line);
    std::string key;
    uint64_t value = 0;

    if (!(iss >> key >> value)) {
      continue;
    }

    // Remove trailing ':' from key if present
    if (!key.empty() && key.back() == ':') {
      key.pop_back();
    }

    if (key == "MemTotal") {
      status.mem_total_kb = value;
    } else if (key == "MemAvailable") {
      status.mem_available_kb = value;
    } else if (key == "Buffers") {
      status.mem_buffers_kb = value;
    } else if (key == "Cached") {
      status.mem_cached_kb = value;
    } else if (key == "SwapTotal") {
      status.swap_total_kb = value;
    } else if (key == "SwapFree") {
      status.swap_free_kb = value;
    }
  }

  return status;
}
