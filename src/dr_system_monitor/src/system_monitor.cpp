#include "system_monitor.h"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "collector/cpu_status_collector.h"
#include "collector/filesystem_status_collector.h"
#include "collector/memory_status_collector.h"
#include "collector/network_status_collector.h"
#include "collector/process_status_collector.h"
#include "dem/fault_client.hpp"
#include "detector/fault_detector_manager.hpp"
#include "drdds/core/drdds_core.h"
#include "log4cplus_dr/dr_logger.hpp"
#include "mapper/system_status_mapper.h"
#include "printer/system_status_printer.h"
#include "publisher/system_status_publisher.h"

// ============================================================================
// 辅助函数
// ============================================================================

void trim_end(std::string& s) {
  while (!s.empty()) {
    char c = s.back();
    if (c == '\n' || c == '\r' || c == '\t' || c == ' ') {
      s.pop_back();
    } else {
      break;
    }
  }
}

namespace {

volatile std::sig_atomic_t g_stop_requested = 0;

void HandleSignal(int signum) {
  g_stop_requested = 1;
  std::cout << "Received signal: " << signum << ", exiting gracefully..." << std::endl;
}

std::string formatFaultEvent(const drdds::msg::FaultEvent& evt) {
  std::ostringstream oss;
  oss << "Fault: " << evt.name() << " [0x" << std::hex << std::uppercase << evt.code() << std::dec << "]"
      << " " << toString(static_cast<FaultType>(evt.type()));

  if (!evt.severities().empty()) {
    oss << " severity=";
    for (size_t i = 0; i < evt.severities().size(); ++i) {
      if (i > 0) oss << ",";
      oss << toString(static_cast<Severity>(evt.severities()[i]));
    }
  }

  if (!evt.resources().empty()) {
    oss << " resources=[";
    for (size_t i = 0; i < evt.resources().size(); ++i) {
      if (i > 0) oss << ",";
      oss << evt.resources()[i];
    }
    oss << "]";
  }

  return oss.str();
}

void logFaultEvent(const std::shared_ptr<DrLogger>& logger, const drdds::msg::FaultEvent& evt) {
  auto msg = formatFaultEvent(evt);
  if (evt.type() == FaultType::START) {
    logger->warn("%s", msg.c_str());
  } else {
    logger->info("%s", msg.c_str());
  }
}

int64_t get_now_s() {
  auto now = std::chrono::steady_clock::now();
  auto duration = now.time_since_epoch();
  return std::chrono::duration_cast<std::chrono::seconds>(duration).count();
}

}  // namespace

// ============================================================================
// SystemMonitor::Impl 实现
// ============================================================================

class SystemMonitor::Impl {
 public:
  std::atomic<bool> running{true};
  std::shared_ptr<DrLogger> logger;
  std::string res_id;

  // 采集器
  CpuStatusCollector cpu_collector;
  FilesystemStatusCollector fs_collector;
  NetworkStatusCollector net_collector;
  MemoryStatusCollector mem_collector;
  ProcessStatusCollector proc_collector;

  // 映射器、发布器、打印器
  SystemStatusMapper mapper;
  SystemStatusPublisher publisher;
  SystemStatusPrinter printer;

  // 故障检测模块（延迟构造，需在 DrDDSManager::Init 之后）
  std::unique_ptr<FaultClient> fault_client;
  FaultDetectorManager fault_detector_manager;

  // 频率配置（单位：秒）
  double cpu_interval = 1.0;
  double process_interval = 5.0;
  double memory_interval = 10.0;
  double network_interval = 10.0;
  double filesystem_interval = 200.0;

  Impl() = default;
};

// ============================================================================
// SystemMonitor 实现
// ============================================================================

SystemMonitor::SystemMonitor() : impl_(std::make_unique<Impl>()) {}

SystemMonitor::~SystemMonitor() = default;

bool SystemMonitor::run(int argc, char* argv[]) {
  (void)argc;
  (void)argv;

  // 设置信号处理
  g_stop_requested = 0;
  std::signal(SIGINT, HandleSignal);
  std::signal(SIGTERM, HandleSignal);
  std::signal(SIGTSTP, HandleSignal);

  // 初始化日志
  DrLogger::initialize("system_status_node", "/var/opt/robot/log", "/var/opt/robot/conf/log.properties");
  impl_->logger = std::make_shared<DrLogger>("");
  impl_->res_id = getSocId();

  // 初始化 DDS
  DrDDSManager::Init(0, "eth0/eth1");
  impl_->logger->info("system_status_node res_id: " + impl_->res_id);

  // 构造 FaultClient（必须在 DrDDSManager::Init 之后，否则 DDS 通道无法正常通信）
  impl_->fault_client = std::make_unique<FaultClient>("system_monitor");

  // 初始化 Publisher
  if (!impl_->publisher.init(impl_->res_id)) {
    impl_->logger->error("Failed to initialize SystemStatusPublisher");
    return false;
  }

  // 初始化故障检测模块
  auto all_config = impl_->fault_client->getAllConfigs();
  impl_->fault_detector_manager.init();
  impl_->fault_detector_manager.configure(all_config);
  impl_->logger->info("Fault detection module initialized");

  // 记录各指标上次发布时间
  auto last_cpu_time = get_now_s();
  auto last_proc_time = last_cpu_time;
  auto last_mem_time = last_cpu_time;
  auto last_net_time = last_cpu_time;
  auto last_fs_time = last_cpu_time;

  // 辅助宏：打印格式化后的字符串数组
#define printMsg(lines)                      \
  for (const auto& line : lines) {           \
    impl_->logger->info("%s", line.c_str()); \
  }

  // 主循环
  while (impl_->running) {
    if (g_stop_requested != 0) {
      impl_->running = false;
      continue;
    }

    auto now = get_now_s();

    // 1. CPU - 1Hz (1 秒间隔) - 最高频率
    if (now - last_cpu_time >= impl_->cpu_interval) {
      auto ts = TimeStamp::now();
      CpuRaw cpu_raw = impl_->cpu_collector.collect();
      auto cpu_msg = impl_->mapper.mapCpu(impl_->res_id, ts, cpu_raw);
      // 故障检测
      auto cpu_fault_events =
          impl_->fault_detector_manager.detect("/cpu_status", std::make_shared<drdds::msg::CPUStatus>(cpu_msg));
      if (!cpu_fault_events.empty()) {
        bool has_start = false;
        for (auto& evt : cpu_fault_events) {
          logFaultEvent(impl_->logger, evt);
          impl_->fault_client->pubEvent(evt);
          if (evt.type() == FaultType::START) has_start = true;
        }
        if (has_start) {
          auto processes = impl_->proc_collector.collect();
          auto dump_lines = impl_->printer.dumpProcessesByCore(cpu_msg, processes);
          for (const auto& line : dump_lines) {
            impl_->logger->warn("%s", line.c_str());
          }
        }
      }
      printMsg(impl_->printer.format(cpu_msg));
      impl_->publisher.pubCpu(cpu_msg);
      last_cpu_time = now;
    }

    // 2. Process - 0.2Hz (5 秒间隔)
    if (now - last_proc_time >= impl_->process_interval) {
      auto ts = TimeStamp::now();
      ProcessRaw proc_filt = impl_->proc_collector.collectFiltered();
      auto proc_msgs = impl_->mapper.mapProcess(impl_->res_id, ts, proc_filt);
      printMsg(impl_->printer.format(proc_msgs));
      impl_->publisher.pubProcesses(proc_msgs);
      last_proc_time = now;
    }

    // 3. Memory - 0.1Hz (10 秒间隔)
    if (now - last_mem_time >= impl_->memory_interval) {
      auto ts = TimeStamp::now();
      MemoryRaw mem_raw = impl_->mem_collector.collect();
      auto mem_msg = impl_->mapper.mapMemory(impl_->res_id, ts, mem_raw);
      // 故障检测
      auto mem_fault_events =
          impl_->fault_detector_manager.detect("/memory_status", std::make_shared<drdds::msg::MemoryStatus>(mem_msg));
      if (!mem_fault_events.empty()) {
        bool has_start = false;
        for (auto& evt : mem_fault_events) {
          logFaultEvent(impl_->logger, evt);
          impl_->fault_client->pubEvent(evt);
          if (evt.type() == FaultType::START) has_start = true;
        }
        if (has_start) {
          auto processes = impl_->proc_collector.collect();
          auto dump_lines = impl_->printer.dumpProcessesByMemory(processes);
          for (const auto& line : dump_lines) {
            impl_->logger->warn("%s", line.c_str());
          }
        }
      }
      printMsg(impl_->printer.format(mem_msg));
      impl_->publisher.pubMemory(mem_msg);
      last_mem_time = now;
    }

    // 4. Network - 0.1Hz (10 秒间隔)
    if (now - last_net_time >= impl_->network_interval) {
      auto ts = TimeStamp::now();
      NetworkRaw net_raw = impl_->net_collector.collect();
      auto net_msgs = impl_->mapper.mapNetwork(impl_->res_id, ts, net_raw);
      // 故障检测
      for (const auto& net_msg : net_msgs) {
        auto net_fault_events = impl_->fault_detector_manager.detect(
            "/network_status", std::make_shared<drdds::msg::NetworkStatus>(net_msg));
        if (!net_fault_events.empty()) {
          for (auto& evt : net_fault_events) {
            logFaultEvent(impl_->logger, evt);
            impl_->fault_client->pubEvent(evt);
          }
        }
      }
      printMsg(impl_->printer.format(net_msgs));
      impl_->publisher.pubNetworks(net_msgs);
      last_net_time = now;
    }

    // 5. Filesystem - 0.005 Hz (200 秒间隔) - 最低频率
    if (now - last_fs_time >= impl_->filesystem_interval) {
      auto ts = TimeStamp::now();
      FilesystemRaw fs_raw = impl_->fs_collector.collect();
      auto fs_msgs = impl_->mapper.mapFilesystem(impl_->res_id, ts, fs_raw);
      // 故障检测
      for (const auto& fs_msg : fs_msgs) {
        auto fs_fault_events = impl_->fault_detector_manager.detect(
            "/filesystem_status", std::make_shared<drdds::msg::FileSystemStatus>(fs_msg));
        if (!fs_fault_events.empty()) {
          for (auto& evt : fs_fault_events) {
            logFaultEvent(impl_->logger, evt);
            impl_->fault_client->pubEvent(evt);
          }
        }
      }
      printMsg(impl_->printer.format(fs_msgs));
      impl_->publisher.pubFilesystems(fs_msgs);
      last_fs_time = now;
    }

    impl_->logger->debug("Published system status");
    std::this_thread::sleep_for(std::chrono::seconds(1));
  }

  impl_->logger->info("system_status_node exit");
  return true;
}
