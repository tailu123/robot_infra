#include "network_status_collector.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

NetworkStatusCollector::NetworkStatusCollector() {}

NetworkRaw NetworkStatusCollector::collect() {
  NetworkRaw results;
  parseNetDev(results);
  checkLinkStatus(results);
  calculateThroughput(results);
  return results;
}

void NetworkStatusCollector::parseNetDev(NetworkRaw& results) {
  std::ifstream ifs("/proc/net/dev");
  if (!ifs.is_open()) {
    return;
  }

  std::string line;
  // Skip the first two header lines
  std::getline(ifs, line);
  std::getline(ifs, line);

  while (std::getline(ifs, line)) {
    if (line.empty()) continue;

    size_t colon_pos = line.find(':');
    if (colon_pos == std::string::npos) continue;

    std::string name = line.substr(0, colon_pos);
    name.erase(0, name.find_first_not_of(" "));
    name.erase(name.find_last_not_of(" ") + 1);

    // Skip virtual interfaces (Scheme 1: check for 'device' symlink in sysfs)
    // Physical interfaces have a 'device' link, virtual ones (lo, docker0, etc.) do not.
    std::string device_path = "/sys/class/net/" + name + "/device";
    if (!std::filesystem::exists(device_path)) {
      continue;
    }

    std::stringstream ss(line.substr(colon_pos + 1));
    NetworkInterfaceStatus iface;
    iface.name = name;

    // Format: rx_bytes rx_packets rx_errs rx_drop rx_fifo rx_frame rx_compressed rx_multicast
    //         tx_bytes tx_packets tx_errs tx_drop tx_fifo tx_colls tx_carrier tx_compressed
    uint64_t dummy;
    ss >> iface.rx_bytes >> iface.rx_packets >> iface.rx_errors >> iface.rx_dropped >> dummy >> dummy >> dummy >>
        dummy >> iface.tx_bytes >> iface.tx_packets >> iface.tx_errors >> iface.tx_dropped;

    // rx_crc_errors is not directly in /proc/net/dev for all drivers,
    // but some systems might have it in /sys/class/net/<name>/statistics/rx_crc_errors
    std::string crc_path = "/sys/class/net/" + name + "/statistics/rx_crc_errors";
    std::ifstream crc_ifs(crc_path);
    if (crc_ifs.is_open()) {
      crc_ifs >> iface.rx_crc_errors;
    } else {
      iface.rx_crc_errors = 0;
    }

    // rx_missed_errors - hardware missed packets due to buffer shortage
    std::string missed_path = "/sys/class/net/" + name + "/statistics/rx_missed_errors";
    std::ifstream missed_ifs(missed_path);
    if (missed_ifs.is_open()) {
      missed_ifs >> iface.rx_missed_errors;
    } else {
      iface.rx_missed_errors = 0;
    }

    results.push_back(iface);
  }
}

void NetworkStatusCollector::checkLinkStatus(NetworkRaw& results) {
  for (auto& iface : results) {
    std::string operstate_path = "/sys/class/net/" + iface.name + "/operstate";
    std::ifstream ifs(operstate_path);
    if (ifs.is_open()) {
      std::string state;
      ifs >> state;
      iface.is_up = (state == "up");
    } else {
      iface.is_up = false;
    }
  }
}

void NetworkStatusCollector::calculateThroughput(NetworkRaw& current_results) {
  auto now = std::chrono::steady_clock::now();

  for (auto& iface : current_results) {
    auto it = last_samples_.find(iface.name);
    if (it != last_samples_.end()) {
      auto& last = it->second;
      auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(now - last.timestamp);

      if (duration.count() > 0) {
        double seconds = duration.count() / 1000.0;
        if (iface.tx_bytes >= last.tx_bytes) {
          iface.tx_bytes_per_sec = static_cast<uint64_t>((iface.tx_bytes - last.tx_bytes) / seconds);
        }
        if (iface.rx_bytes >= last.rx_bytes) {
          iface.rx_bytes_per_sec = static_cast<uint64_t>((iface.rx_bytes - last.rx_bytes) / seconds);
        }
      }
    }

    // Update last sample
    last_samples_[iface.name] = {now, iface.tx_bytes, iface.rx_bytes};
  }
}
