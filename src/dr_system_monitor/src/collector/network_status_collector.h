#pragma once

#include <chrono>
#include <map>
#include <string>
#include <vector>

#include "system_types.h"

class NetworkStatusCollector {
 public:
  NetworkStatusCollector();

  /**
   * @brief Collects network statistics for all interfaces
   * @return NetworkRaw containing info for each iface
   */
  NetworkRaw collect();

 private:
  struct InterfaceSample {
    std::chrono::steady_clock::time_point timestamp;
    uint64_t tx_bytes;
    uint64_t rx_bytes;
  };

  void parseNetDev(NetworkRaw& results);
  void checkLinkStatus(NetworkRaw& results);
  void calculateThroughput(NetworkRaw& current_results);

  std::map<std::string, InterfaceSample> last_samples_;
};
