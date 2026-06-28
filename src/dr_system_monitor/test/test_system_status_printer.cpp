/**
 * @file test_system_status_printer.cpp
 * @brief SystemStatusPrinter 单元测试
 * @details 基于实际输出 dog.1.txt.txt 设计测试用例
 *          默认返回成功，用户可查看打印输出分析日志对齐情况
 */

#include <gtest/gtest.h>

#include <iostream>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "printer/system_status_printer.h"
#include "system_types.h"

using namespace drdds;
using CPUStatus = drdds::msg::CPUStatus;
using FileSystemStatus = drdds::msg::FileSystemStatus;
using NetworkStatus = drdds::msg::NetworkStatus;
using ProcessStatus = drdds::msg::ProcessStatus;

class SystemStatusPrinterTest : public ::testing::Test {
 protected:
  void SetUp() override { printer_ = std::make_shared<SystemStatusPrinter>(); }

  void TearDown() override { printer_.reset(); }

  std::shared_ptr<SystemStatusPrinter> printer_;
};

// ========== CPUStatus 测试 ==========

/**
 * @brief 测试 CPUStatus 格式化 - 基本功能
 */
TEST_F(SystemStatusPrinterTest, CPUStatus_Basic) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_103");
  msg->timestamp().sec(1772011240);
  msg->timestamp().nanosec(817979584);  // sec, nsec
  msg->package_temp(41100);             // 41.1°C (m°C)
  msg->avg_util(0);                     // 0.0%
  msg->temps({41600, 41600, 39800, 42500, 41600, 39800, 40700});
  msg->util({});
  msg->cur_freq_khz({1800000, 1800000, 1800000, 1800000, 2352000, 2352000, 2352000, 2352000});
  msg->gov_policy({"performance", "performance", "performance", "performance", "performance", "performance",
                   "performance", "performance"});

  auto lines = printer_->format(*msg);

  // 验证输出行数
  EXPECT_GT(lines.size(), 0);

  // 打印输出供用户对比分析
  std::cout << "\n========== CPUStatus 输出 ==========" << std::endl;
  for (const auto& line : lines) {
    std::cout << line << std::endl;
  }
  std::cout << "======================================" << std::endl;

  // 基本验证：应包含关键字段
  EXPECT_TRUE(lines[0].find("CPU.msg") != std::string::npos);
}

/**
 * @brief 测试 CPUStatus 格式化 - 多个核心
 */
TEST_F(SystemStatusPrinterTest, CPUStatus_MultiCore) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_103");
  msg->timestamp().sec(1772011240);
  msg->timestamp().nanosec(856983000);
  msg->package_temp(41100);  // 41.1°C
  msg->avg_util(0);          // 0.0%

  // 8个核心的温度
  msg->temps({41600, 41600, 39800, 42500, 41600, 39800, 40700, 41000});
  msg->util({});

  // 8个核心的频率 (kHz -> MHz 显示)
  msg->cur_freq_khz({1800000, 1800000, 1800000, 1800000, 2352000, 2352000, 2352000, 2352000});

  // governor 策略
  msg->gov_policy({"performance", "performance", "performance", "performance", "performance", "performance",
                   "performance", "performance"});

  auto lines = printer_->format(*msg);

  std::cout << "\n========== CPUStatus MultiCore 输出 ==========" << std::endl;
  for (const auto& line : lines) {
    std::cout << line << std::endl;
  }
  std::cout << "================================================" << std::endl;

  EXPECT_GT(lines.size(), 0);
}

// ========== FileSystemStatus 测试 ==========

/**
 * @brief 测试 FileSystemStatus 格式化 - 单条记录
 */
TEST_F(SystemStatusPrinterTest, FileSystemStatus_Single) {
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->timestamp().sec(1772011240);
  msg->timestamp().nanosec(856983000);
  msg->mount_point("/userdata");
  msg->used_bytes(1971LL * 1024 * 1024);    // 1971.73 MB
  msg->total_bytes(19608LL * 1024 * 1024);  // 19608.58 MB
  msg->fs_type("ext4");
  msg->used_inodes(6702);
  msg->free_inodes(1279442);
  msg->is_readonly(false);

  auto lines = printer_->format(*msg);

  std::cout << "\n========== FileSystemStatus Single 输出 ==========" << std::endl;
  for (const auto& line : lines) {
    std::cout << line << std::endl;
  }
  std::cout << "===================================================" << std::endl;

  EXPECT_GT(lines.size(), 0);
  EXPECT_TRUE(lines[0].find("/userdata") != std::string::npos);
}

/**
 * @brief 测试 FileSystemStatus 格式化 - 多个文件系统
 */
TEST_F(SystemStatusPrinterTest, FileSystemStatus_Multiple) {
  std::vector<FileSystemStatus> msgs;

  // 添加多个文件系统记录
  std::vector<std::tuple<std::string, double, double, std::string, bool>> fs_data = {
      {"/root-ro", 7617.91, 8362.03, "ext4", true},
      {"/userdata", 1971.73, 19608.58, "ext4", false},
      {"/boot", 91.04, 223.73, "ext4", false},
      {"/var/opt/robot/log", 4034.27, 7779.20, "ext4", false},
      {"/var/opt/robot/conf", 0.04, 89.69, "ext4", false},
      {"/opt/robot", 262.44, 7775.79, "ext4", false},
      {"/var/opt/robot/data", 17411.52, 62687.99, "ext4", false},
      {"/var/log", 203.84, 1930.74, "ext4", false},
      {"/var/opt/robot/record", 4210.46, 7779.20, "ext4", false},
  };

  for (const auto& [mount, used_mb, total_mb, fstype, ro] : fs_data) {
    auto msg = std::make_shared<FileSystemStatus>();
    msg->soc_id("CPU_103");
    msg->timestamp().sec(1772011240);
    msg->timestamp().nanosec(856983000);
    msg->mount_point(mount);
    msg->used_bytes(static_cast<int64_t>(used_mb * 1024 * 1024));
    msg->total_bytes(static_cast<int64_t>(total_mb * 1024 * 1024));
    msg->fs_type(fstype);
    msg->used_inodes(100);
    msg->free_inodes(1000);
    msg->is_readonly(ro);
    msgs.push_back(*msg);
  }

  auto lines = printer_->format(msgs);

  std::cout << "\n========== FileSystemStatus Multiple 输出 ==========" << std::endl;
  for (const auto& line : lines) {
    std::cout << line << std::endl;
  }
  std::cout << "=====================================================" << std::endl;

  // 验证：第1行是分隔符，第2行是表头，第3行是分隔符，第4行开始是数据
  EXPECT_GE(lines.size(), 3);
  EXPECT_TRUE(lines[0].find("FileSystem.msg") != std::string::npos);
  EXPECT_TRUE(lines[1].find("MountPoint") != std::string::npos);
}

/**
 * @brief 测试 FileSystemStatus 格式化 - 只读文件系统
 */
TEST_F(SystemStatusPrinterTest, FileSystemStatus_ReadOnly) {
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->timestamp().sec(1772011240);
  msg->timestamp().nanosec(856983000);
  msg->mount_point("/root-ro");
  msg->used_bytes(static_cast<int64_t>(7617.91 * 1024 * 1024));
  msg->total_bytes(static_cast<int64_t>(8362.03 * 1024 * 1024));
  msg->fs_type("ext4");
  msg->used_inodes(210848);
  msg->free_inodes(342944);
  msg->is_readonly(true);

  auto lines = printer_->format(*msg);

  std::cout << "\n========== FileSystemStatus ReadOnly 输出 ==========" << std::endl;
  for (const auto& line : lines) {
    std::cout << line << std::endl;
  }
  std::cout << "====================================================" << std::endl;

  EXPECT_GT(lines.size(), 0);
  EXPECT_TRUE(lines[0].find("YES") != std::string::npos);
}

// ========== NetworkStatus 测试 ==========

/**
 * @brief 测试 NetworkStatus 格式化 - 单条记录
 */
TEST_F(SystemStatusPrinterTest, NetworkStatus_Single) {
  auto msg = std::make_shared<NetworkStatus>();
  msg->soc_id("CPU_103");
  msg->timestamp().sec(1772011240);
  msg->timestamp().nanosec(856983000);
  msg->iface("eth0");
  msg->is_up(true);
  msg->tx_bytes_per_sec(0);
  msg->rx_bytes_per_sec(0);
  msg->tx_packets(54519472);
  msg->rx_packets(615605043);
  msg->tx_dropped(0);
  msg->rx_dropped(0);
  msg->tx_errors(0);
  msg->rx_errors(0);
  msg->rx_crc_errors(0);
  msg->rx_missed_errors(0);

  auto lines = printer_->format(*msg);

  std::cout << "\n========== NetworkStatus Single 输出 ==========" << std::endl;
  for (const auto& line : lines) {
    std::cout << line << std::endl;
  }
  std::cout << "=================================================" << std::endl;

  EXPECT_GT(lines.size(), 0);
  EXPECT_TRUE(lines[0].find("eth0") != std::string::npos);
  EXPECT_TRUE(lines[0].find("UP") != std::string::npos);
}

/**
 * @brief 测试 NetworkStatus 格式化 - 多个网络接口
 */
TEST_F(SystemStatusPrinterTest, NetworkStatus_Multiple) {
  std::vector<NetworkStatus> msgs;

  // 添加多个网络接口记录
  std::vector<std::tuple<std::string, bool, uint64_t, uint64_t>> net_data = {
      {"eth1", true, 116803600, 116839956},
      {"eth0", true, 54519472, 615605043},
      {"eth2", true, 22600219, 14211619},
      {"wlan0", true, 2394093, 801572},
      {"p2p0", false, 0, 0},
  };

  for (const auto& [iface, up, tx_pkts, rx_pkts] : net_data) {
    auto msg = std::make_shared<NetworkStatus>();
    msg->soc_id("CPU_103");
    msg->timestamp().sec(1772011240);
    msg->timestamp().nanosec(856983000);
    msg->iface(iface);
    msg->is_up(up);
    msg->tx_bytes_per_sec(0);
    msg->rx_bytes_per_sec(0);
    msg->tx_packets(tx_pkts);
    msg->rx_packets(rx_pkts);
    msg->tx_dropped(0);
    msg->rx_dropped(0);
    msg->tx_errors(0);
    msg->rx_errors(0);
    msg->rx_crc_errors(0);
    msg->rx_missed_errors(0);
    msgs.push_back(*msg);
  }

  auto lines = printer_->format(msgs);

  std::cout << "\n========== NetworkStatus Multiple 输出 ==========" << std::endl;
  for (const auto& line : lines) {
    std::cout << line << std::endl;
  }
  std::cout << "==================================================" << std::endl;

  EXPECT_GE(lines.size(), 3);
  EXPECT_TRUE(lines[0].find("Network.msg") != std::string::npos);
}

/**
 * @brief 测试 NetworkStatus 格式化 - 有错误统计
 */
TEST_F(SystemStatusPrinterTest, NetworkStatus_WithErrors) {
  auto msg = std::make_shared<NetworkStatus>();
  msg->soc_id("CPU_103");
  msg->timestamp().sec(1772011240);
  msg->timestamp().nanosec(856983000);
  msg->iface("eth2");
  msg->is_up(true);
  msg->tx_bytes_per_sec(0);
  msg->rx_bytes_per_sec(0);
  msg->tx_packets(22600219);
  msg->rx_packets(14211619);
  msg->tx_dropped(0);
  msg->rx_dropped(101);  // 有丢包
  msg->tx_errors(0);
  msg->rx_errors(0);
  msg->rx_crc_errors(0);
  msg->rx_missed_errors(0);

  auto lines = printer_->format(*msg);

  std::cout << "\n========== NetworkStatus WithErrors 输出 ==========" << std::endl;
  for (const auto& line : lines) {
    std::cout << line << std::endl;
  }
  std::cout << "===================================================" << std::endl;

  EXPECT_GT(lines.size(), 0);
}

// ========== MemoryStatus 测试 ==========

/**
 * @brief 测试 MemoryStatus 格式化
 */
TEST_F(SystemStatusPrinterTest, MemoryStatus_Basic) {
  auto msg = std::make_shared<SystemStatusPrinter::MemoryStatus>();
  msg->soc_id("CPU_103");
  msg->timestamp().sec(1772011240);
  msg->timestamp().nanosec(856983000);
  msg->mem_total_kb(15691530);      // 15691.53 MB
  msg->mem_available_kb(10283520);  // 10283.52 MB
  msg->mem_cached_kb(10388900);     // 10388.90 MB
  msg->mem_buffers_kb(362730);      // 362.73 MB
  msg->swap_total_kb(0);
  msg->swap_free_kb(0);

  auto lines = printer_->format(*msg);

  std::cout << "\n========== MemoryStatus 输出 ==========" << std::endl;
  for (const auto& line : lines) {
    std::cout << line << std::endl;
  }
  std::cout << "=========================================" << std::endl;

  EXPECT_GT(lines.size(), 0);
  EXPECT_TRUE(lines[0].find("Memory.msg") != std::string::npos);
  EXPECT_TRUE(lines[3].find("CPU_103") != std::string::npos);
}

/**
 * @brief 测试 MemoryStatus 格式化 - 有Swap空间
 */
TEST_F(SystemStatusPrinterTest, MemoryStatus_WithSwap) {
  auto msg = std::make_shared<SystemStatusPrinter::MemoryStatus>();
  msg->soc_id("CPU_103");
  msg->timestamp().sec(1772011240);
  msg->timestamp().nanosec(856983000);
  msg->mem_total_kb(16000000);     // 16000 MB
  msg->mem_available_kb(8000000);  // 8000 MB
  msg->mem_cached_kb(4000000);     // 4000 MB
  msg->mem_buffers_kb(500000);     // 500 MB
  msg->swap_total_kb(4000000);     // 4000 MB
  msg->swap_free_kb(3000000);      // 3000 MB

  auto lines = printer_->format(*msg);

  std::cout << "\n========== MemoryStatus WithSwap 输出 ==========" << std::endl;
  for (const auto& line : lines) {
    std::cout << line << std::endl;
  }
  std::cout << "=================================================" << std::endl;

  EXPECT_GT(lines.size(), 0);
}

// ========== ProcessStatus 测试 ==========

/**
 * @brief 测试 ProcessStatus 格式化 - 单条记录
 */
TEST_F(SystemStatusPrinterTest, ProcessStatus_Single) {
  auto msg = std::make_shared<ProcessStatus>();
  msg->soc_id("CPU_103");
  msg->timestamp().sec(1772011240);
  msg->timestamp().nanosec(856983000);
  msg->pid(2590);
  msg->state("S");
  msg->lifecycle(1);           // NEW
  msg->rss_kb(1055LL * 1024);  // 105.5 MB
  msg->vms_kb(2022LL * 1024);  // 2022.3 MB
  msg->shm_kb(0);
  msg->anon_kb(96LL * 1024);  // 9.6 MB
  msg->cpu_usage_pct(0);
  msg->utime(66279);
  msg->stime(89301);
  msg->start_time_sec(1772011240 - 3600);  // 1小时前
  msg->num_threads(30);
  msg->num_fds(0);
  msg->read_bytes(0);
  msg->write_bytes(0);
  msg->ctx_vol(19843);
  msg->ctx_invol(235);
  msg->minflt(0);
  msg->majflt(0);
  msg->cmd("./ctrlmcu_node");

  auto lines = printer_->format(*msg);

  std::cout << "\n========== ProcessStatus Single 输出 ==========" << std::endl;
  for (const auto& line : lines) {
    std::cout << line << std::endl;
  }
  std::cout << "================================================" << std::endl;

  EXPECT_GT(lines.size(), 0);
  EXPECT_TRUE(lines[0].find("ctrlmcu_node") != std::string::npos);
}

/**
 * @brief 测试 ProcessStatus 格式化 - 多个进程
 */
TEST_F(SystemStatusPrinterTest, ProcessStatus_Multiple) {
  std::vector<ProcessStatus> msgs;

  // 添加多个进程记录
  std::vector<std::tuple<int, std::string, std::string, uint64_t, uint64_t, int>> proc_data = {
      {1, "S", "/sbin/init", 9, 165, 1},
      {520, "S", "/lib/systemd/systemd-journald", 43, 136, 1},
      {2590, "S", "./ctrlmcu_node", 105, 2022, 30},
      {2594, "S", "./gps_node", 197, 1181, 19},
      {2599, "S", "./cpu_node", 83, 942, 16},
      {2602, "S", "./yesense_node", 84, 1276, 19},
      {2606, "S", "./rslidar", 484, 2623, 29},
  };

  for (const auto& [pid, state, cmd, rss_mb, vms_mb, threads] : proc_data) {
    auto msg = std::make_shared<ProcessStatus>();
    msg->soc_id("CPU_103");
    msg->timestamp().sec(1772011240);
    msg->timestamp().nanosec(856983000);
    msg->pid(pid);
    msg->state(state);
    msg->lifecycle(1);  // NEW
    msg->rss_kb(rss_mb * 1024);
    msg->vms_kb(vms_mb * 1024);
    msg->shm_kb(0);
    msg->anon_kb(0);
    msg->cpu_usage_pct(0);
    msg->utime(0);
    msg->stime(0);
    msg->start_time_sec(1772011240 - 86400);  // 1天前
    msg->num_threads(threads);
    msg->num_fds(0);
    msg->read_bytes(0);
    msg->write_bytes(0);
    msg->ctx_vol(0);
    msg->ctx_invol(0);
    msg->minflt(0);
    msg->majflt(0);
    msg->cmd(cmd);
    msgs.push_back(*msg);
  }

  auto lines = printer_->format(msgs);

  std::cout << "\n========== ProcessStatus Multiple 输出 ==========" << std::endl;
  for (const auto& line : lines) {
    std::cout << line << std::endl;
  }
  std::cout << "==================================================" << std::endl;

  // 验证：第1行是分隔符，第2行是表头，第3行是分隔符，第4行开始是数据
  EXPECT_GE(lines.size(), 3);
  EXPECT_TRUE(lines[0].find("Process.msg") != std::string::npos);
}

/**
 * @brief 测试 ProcessStatus 格式化 - 不同生命周期状态
 */
TEST_F(SystemStatusPrinterTest, ProcessStatus_LifecycleStates) {
  std::vector<ProcessStatus> msgs;

  // 测试不同 lifecycle 状态
  // 0=UNK, 1=NEW, 2=ACT, 3=DEL, 其他=INV
  std::vector<std::tuple<int, int, std::string>> lifecycle_data = {
      {1001, 0, "UNK_process"},   // UNKNOWN
      {1002, 1, "NEW_process"},   // NEW
      {1003, 2, "ACT_process"},   // ACTIVE
      {1004, 3, "DEL_process"},   // DELETED
      {1005, 99, "INV_process"},  // INVALID
  };

  for (const auto& [pid, lifecycle, cmd] : lifecycle_data) {
    auto msg = std::make_shared<ProcessStatus>();
    msg->soc_id("CPU_103");
    msg->timestamp().sec(1772011240);
    msg->timestamp().nanosec(856983000);
    msg->pid(pid);
    msg->state("S");
    msg->lifecycle(lifecycle);
    msg->rss_kb(100 * 1024);
    msg->vms_kb(200 * 1024);
    msg->shm_kb(0);
    msg->anon_kb(0);
    msg->cpu_usage_pct(0);
    msg->utime(0);
    msg->stime(0);
    msg->start_time_sec(1772011240 - 3600);
    msg->num_threads(1);
    msg->num_fds(0);
    msg->read_bytes(0);
    msg->write_bytes(0);
    msg->ctx_vol(0);
    msg->ctx_invol(0);
    msg->minflt(0);
    msg->majflt(0);
    msg->cmd(cmd);
    msgs.push_back(*msg);
  }

  auto lines = printer_->format(msgs);

  std::cout << "\n========== ProcessStatus Lifecycle 输出 ==========" << std::endl;
  for (const auto& line : lines) {
    std::cout << line << std::endl;
  }
  std::cout << "===================================================" << std::endl;

  EXPECT_GE(lines.size(), 3);
}

// ========== 空数据测试 ==========

/**
 * @brief 测试空消息处理
 */
TEST_F(SystemStatusPrinterTest, EmptyMessages) {
  // 空向量应该返回空结果
  std::vector<FileSystemStatus> empty_fs;
  auto fs_lines = printer_->format(empty_fs);
  EXPECT_EQ(fs_lines.size(), 0);

  std::vector<NetworkStatus> empty_net;
  auto net_lines = printer_->format(empty_net);
  EXPECT_EQ(net_lines.size(), 0);

  std::vector<ProcessStatus> empty_proc;
  auto proc_lines = printer_->format(empty_proc);
  EXPECT_EQ(proc_lines.size(), 0);
}

// ========== 完整输出测试 - 模拟 dog.1.txt.txt 的完整输出 ==========

/**
 * @brief 测试完整系统状态输出 - 模拟实际运行场景
 */
TEST_F(SystemStatusPrinterTest, FullSystemStatus_Simulation) {
  std::cout << "\n========== 完整系统状态输出模拟 ==========" << std::endl;

  // 1. CPU 状态
  {
    auto msg = std::make_shared<CPUStatus>();
    msg->soc_id("CPU_103");
    msg->timestamp().sec(1772011240);
    msg->timestamp().nanosec(856983000);
    msg->package_temp(41100);
    msg->avg_util(0);
    msg->temps({41600, 41600, 39800, 42500, 41600, 39800, 40700});
    msg->util({});
    msg->cur_freq_khz({1800000, 1800000, 1800000, 1800000, 2352000, 2352000, 2352000, 2352000});
    msg->gov_policy({"performance", "performance", "performance", "performance", "performance", "performance",
                     "performance", "performance"});

    auto lines = printer_->format(*msg);
    for (const auto& line : lines) {
      std::cout << line << std::endl;
    }
  }

  // 2. 文件系统状态
  {
    std::vector<FileSystemStatus> msgs;
    std::vector<std::tuple<std::string, double, double, std::string, bool>> fs_data = {
        {"/root-ro", 7617.91, 8362.03, "ext4", true},
        {"/userdata", 1971.73, 19608.58, "ext4", false},
        {"/boot", 91.04, 223.73, "ext4", false},
    };

    for (const auto& [mount, used_mb, total_mb, fstype, ro] : fs_data) {
      auto msg = std::make_shared<FileSystemStatus>();
      msg->soc_id("CPU_103");
      msg->timestamp().sec(1772011240);
      msg->timestamp().nanosec(856983000);
      msg->mount_point(mount);
      msg->used_bytes(static_cast<int64_t>(used_mb * 1024 * 1024));
      msg->total_bytes(static_cast<int64_t>(total_mb * 1024 * 1024));
      msg->fs_type(fstype);
      msg->used_inodes(100);
      msg->free_inodes(1000);
      msg->is_readonly(ro);
      msgs.push_back(*msg);
    }

    auto lines = printer_->format(msgs);
    for (const auto& line : lines) {
      std::cout << line << std::endl;
    }
  }

  // 3. 网络状态
  {
    std::vector<NetworkStatus> msgs;
    std::vector<std::tuple<std::string, bool, uint64_t, uint64_t>> net_data = {
        {"eth0", true, 54519472, 615605043},
        {"eth1", true, 116803600, 116839956},
    };

    for (const auto& [iface, up, tx_pkts, rx_pkts] : net_data) {
      auto msg = std::make_shared<NetworkStatus>();
      msg->soc_id("CPU_103");
      msg->timestamp().sec(1772011240);
      msg->timestamp().nanosec(856983000);
      msg->iface(iface);
      msg->is_up(up);
      msg->tx_bytes_per_sec(0);
      msg->rx_bytes_per_sec(0);
      msg->tx_packets(tx_pkts);
      msg->rx_packets(rx_pkts);
      msg->tx_dropped(0);
      msg->rx_dropped(0);
      msg->tx_errors(0);
      msg->rx_errors(0);
      msg->rx_crc_errors(0);
      msg->rx_missed_errors(0);
      msgs.push_back(*msg);
    }

    auto lines = printer_->format(msgs);
    for (const auto& line : lines) {
      std::cout << line << std::endl;
    }
  }

  // 4. 内存状态
  {
    auto msg = std::make_shared<SystemStatusPrinter::MemoryStatus>();
    msg->soc_id("CPU_103");
    msg->timestamp().sec(1772011240);
    msg->timestamp().nanosec(856983000);
    msg->mem_total_kb(15691530);
    msg->mem_available_kb(10283520);
    msg->mem_cached_kb(10388900);
    msg->mem_buffers_kb(362730);
    msg->swap_total_kb(0);
    msg->swap_free_kb(0);

    auto lines = printer_->format(*msg);
    for (const auto& line : lines) {
      std::cout << line << std::endl;
    }
  }

  // 5. 进程状态
  {
    std::vector<ProcessStatus> msgs;
    std::vector<std::tuple<int, std::string, int, std::string>> proc_data = {
        {2590, "S", 105, "./ctrlmcu_node"},
        {2594, "S", 197, "./gps_node"},
        {2694, "S", 149, "./basic_server"},
    };

    for (const auto& [pid, state, rss_mb, cmd] : proc_data) {
      auto msg = std::make_shared<ProcessStatus>();
      msg->soc_id("CPU_103");
      msg->timestamp().sec(1772011240);
      msg->timestamp().nanosec(856983000);
      msg->pid(pid);
      msg->state(state);
      msg->lifecycle(1);
      msg->rss_kb(rss_mb * 1024);
      msg->vms_kb((rss_mb * 2) * 1024);
      msg->shm_kb(0);
      msg->anon_kb(0);
      msg->cpu_usage_pct(0);
      msg->utime(0);
      msg->stime(0);
      msg->start_time_sec(1772011240 - 3600);
      msg->num_threads(10);
      msg->num_fds(0);
      msg->read_bytes(0);
      msg->write_bytes(0);
      msg->ctx_vol(0);
      msg->ctx_invol(0);
      msg->minflt(0);
      msg->majflt(0);
      msg->cmd(cmd);
      msgs.push_back(*msg);
    }

    auto lines = printer_->format(msgs);
    for (const auto& line : lines) {
      std::cout << line << std::endl;
    }
  }

  std::cout << "==============================================" << std::endl;

  // 默认通过测试，用户可查看输出分析对齐
  SUCCEED();
}

// ========== dumpProcessesByCore 测试 ==========

/**
 * @brief 测试 dumpProcessesByCore - 空进程列表应返回空
 */
TEST_F(SystemStatusPrinterTest, DumpProcessesByCore_EmptyProcesses) {
  CPUStatus cpu_msg;
  cpu_msg.util({30, 85, 20, 45});
  cpu_msg.temps({40, 41, 39, 42});
  cpu_msg.cur_freq_khz({1800000, 1800000, 1800000, 1800000});
  cpu_msg.gov_policy({"perf", "perf", "perf", "perf"});

  std::vector<ProcessInfo> processes;
  auto lines = printer_->dumpProcessesByCore(cpu_msg, processes);
  EXPECT_EQ(lines.size(), 0);
}

/**
 * @brief 测试 dumpProcessesByCore - 所有核心利用率低于50%，只输出Util表
 */
TEST_F(SystemStatusPrinterTest, DumpProcessesByCore_AllCoresLow) {
  CPUStatus cpu_msg;
  cpu_msg.util({30, 20, 45, 10});
  cpu_msg.temps({40, 41, 39, 42});
  cpu_msg.cur_freq_khz({1800000, 1800000, 1800000, 1800000});
  cpu_msg.gov_policy({"perf", "perf", "perf", "perf"});

  std::vector<ProcessInfo> processes;
  ProcessInfo p;
  p.pid = 1001;
  p.cmd = "test_proc";
  p.state = "S";
  p.processor = 0;
  p.cpu_usage_pct = 25.0;
  p.rss_kb = 50 * 1024;
  p.num_threads = 2;
  processes.push_back(p);

  auto lines = printer_->dumpProcessesByCore(cpu_msg, processes);
  // 4 cores all <= 50%: 3 (title+header+separator) + 4 (data rows) = 7 lines
  ASSERT_EQ(lines.size(), 7);
  EXPECT_TRUE(lines[0].find("Per-Core Utilization") != std::string::npos);
}

/**
 * @brief 测试 dumpProcessesByCore - 基本功能：含Util表和Core进程表
 */
TEST_F(SystemStatusPrinterTest, DumpProcessesByCore_Basic) {
  // 4 cores, core 1 处于85%高负载（触发进程表输出）
  CPUStatus cpu_msg;
  cpu_msg.util({30, 85, 20, 45});
  cpu_msg.temps({40, 41, 39, 42});
  cpu_msg.cur_freq_khz({1800000, 1800000, 1800000, 2352000});
  cpu_msg.gov_policy({"performance", "performance", "performance", "performance"});

  std::vector<ProcessInfo> processes;

  auto add_proc = [&](int pid, const char* cmd, int core, double cpu) {
    ProcessInfo p;
    p.pid = pid;
    p.cmd = cmd;
    p.state = "S";
    p.processor = core;
    p.cpu_usage_pct = cpu;
    p.rss_kb = 50 * 1024;
    p.num_threads = 5;
    processes.push_back(p);
  };

  add_proc(1001, "proc_a", 1, 45.5);  // Core 1, high CPU
  add_proc(1002, "proc_b", 1, 30.2);  // Core 1
  add_proc(1003, "proc_c", 0, 10.0);  // Core 0 (low util, no process table)
  add_proc(1004, "proc_d", 1, 5.1);   // Core 1
  add_proc(1005, "proc_e", 1, 0.3);   // Core 1, but below 1% filter

  auto lines = printer_->dumpProcessesByCore(cpu_msg, processes);

  // Util table: 3 (title+header+separator) + 4 (data rows) = 7 lines
  // Core 1 process table: title + header + separator + 3 data rows (proc_a,b,d) = 6 lines
  // Total: 13 lines
  ASSERT_EQ(lines.size(), 13);
  EXPECT_TRUE(lines[0].find("Per-Core Utilization") != std::string::npos);
  EXPECT_TRUE(lines[4].find("| 1 | 85") != std::string::npos);
  EXPECT_TRUE(lines[7].find("Processes on Core 1") != std::string::npos);
  EXPECT_TRUE(lines[10].find("proc_a") != std::string::npos);
  EXPECT_TRUE(lines[11].find("proc_b") != std::string::npos);
  EXPECT_TRUE(lines[12].find("proc_d") != std::string::npos);
}

/**
 * @brief 测试 dumpProcessesByCore - 排序（按CPU%降序）
 */
TEST_F(SystemStatusPrinterTest, DumpProcessesByCore_SortOrder) {
  CPUStatus cpu_msg;
  cpu_msg.util({90, 30});  // 2 cores, core 0 高负载
  cpu_msg.temps({40, 41});
  cpu_msg.cur_freq_khz({1800000, 1800000});
  cpu_msg.gov_policy({"perf", "perf"});

  std::vector<ProcessInfo> processes;
  auto add_proc = [&](int pid, double cpu) {
    ProcessInfo p;
    p.pid = pid;
    p.cmd = "p" + std::to_string(pid);
    p.state = "R";
    p.processor = 0;
    p.cpu_usage_pct = cpu;
    p.rss_kb = 10 * 1024;
    p.num_threads = 1;
    processes.push_back(p);
  };
  add_proc(1003, 5.0);
  add_proc(1001, 45.0);
  add_proc(1004, 1.5);
  add_proc(1002, 30.0);

  auto lines = printer_->dumpProcessesByCore(cpu_msg, processes);
  // 2 cores: util table 5 lines, core 0 proc table 7 lines = 12 lines
  ASSERT_EQ(lines.size(), 12);
  // Sort order: 45% > 30% > 5% > 1.5% → lines[8..11]
  EXPECT_TRUE(lines[8].find("p1001") != std::string::npos);
  EXPECT_TRUE(lines[9].find("p1002") != std::string::npos);
  EXPECT_TRUE(lines[10].find("p1003") != std::string::npos);
  EXPECT_TRUE(lines[11].find("p1004") != std::string::npos);
}

// ========== dumpProcessesByMemory 测试 ==========

/**
 * @brief 测试 dumpProcessesByMemory - 空进程列表应返回空
 */
TEST_F(SystemStatusPrinterTest, DumpProcessesByMemory_Empty) {
  std::vector<ProcessInfo> processes;
  auto lines = printer_->dumpProcessesByMemory(processes);
  EXPECT_EQ(lines.size(), 0);
}

/**
 * @brief 测试 dumpProcessesByMemory - 所有进程RSS低于50MB阈值应返回空
 */
TEST_F(SystemStatusPrinterTest, DumpProcessesByMemory_AllBelowThreshold) {
  std::vector<ProcessInfo> processes;

  ProcessInfo p;
  p.pid = 1001;
  p.cmd = "small_proc";
  p.state = "S";
  p.rss_kb = 30 * 1024;  // 30MB < 50MB
  p.anon_kb = 10 * 1024;
  processes.push_back(p);

  p.pid = 1002;
  p.cmd = "tiny_proc";
  p.rss_kb = 10 * 1024;  // 10MB < 50MB
  p.anon_kb = 5 * 1024;
  processes.push_back(p);

  auto lines = printer_->dumpProcessesByMemory(processes);
  EXPECT_EQ(lines.size(), 0);
}

/**
 * @brief 测试 dumpProcessesByMemory - 基本功能
 */
TEST_F(SystemStatusPrinterTest, DumpProcessesByMemory_Basic) {
  std::vector<ProcessInfo> processes;

  auto add_proc = [&](int pid, const char* cmd, uint64_t rss_kb, uint64_t anon_kb) {
    ProcessInfo p;
    p.pid = pid;
    p.cmd = cmd;
    p.state = "S";
    p.rss_kb = rss_kb;
    p.anon_kb = anon_kb;
    processes.push_back(p);
  };

  add_proc(1001, "big_proc", 200 * 1024, 150 * 1024);   // Above threshold
  add_proc(1002, "small_proc", 20 * 1024, 10 * 1024);   // Below threshold, filtered
  add_proc(1003, "medium_proc", 80 * 1024, 60 * 1024);  // Above threshold

  auto lines = printer_->dumpProcessesByMemory(processes);
  // 3 lines (title+header+separator) + 2 data rows = 5 lines
  ASSERT_EQ(lines.size(), 5);
  EXPECT_TRUE(lines[0].find("Memory Top Processes") != std::string::npos);
  EXPECT_TRUE(lines[3].find("big_proc") != std::string::npos);
  EXPECT_TRUE(lines[4].find("medium_proc") != std::string::npos);
}

/**
 * @brief 测试 dumpProcessesByMemory - Top 20 限制
 */
TEST_F(SystemStatusPrinterTest, DumpProcessesByMemory_Top20) {
  std::vector<ProcessInfo> processes;
  for (int i = 1; i <= 25; ++i) {
    ProcessInfo p;
    p.pid = 1000 + i;
    p.cmd = "proc" + std::to_string(i);
    p.state = "S";
    p.rss_kb = (100 + i) * 1024;  // 100+ MB each
    p.anon_kb = p.rss_kb / 2;
    processes.push_back(p);
  }

  auto lines = printer_->dumpProcessesByMemory(processes);
  // 3 (title+header+separator) + 20 (data rows) = 23 lines
  ASSERT_EQ(lines.size(), 23);
}

/**
 * @brief 测试 dumpProcessesByMemory - 排序（按RSS降序）
 */
TEST_F(SystemStatusPrinterTest, DumpProcessesByMemory_SortOrder) {
  std::vector<ProcessInfo> processes;

  auto add_proc = [&](int pid, uint64_t rss_kb) {
    ProcessInfo p;
    p.pid = pid;
    p.cmd = "p" + std::to_string(pid);
    p.state = "S";
    p.rss_kb = rss_kb;
    p.anon_kb = rss_kb;
    processes.push_back(p);
  };

  add_proc(1003, 60 * 1024);   // 3rd
  add_proc(1001, 200 * 1024);  // 1st
  add_proc(1004, 55 * 1024);   // 4th
  add_proc(1002, 100 * 1024);  // 2nd

  auto lines = printer_->dumpProcessesByMemory(processes);
  // 3 (title+header+separator) + 4 data rows = 7 lines
  ASSERT_EQ(lines.size(), 7);
  // Sort order: 200MB > 100MB > 60MB > 55MB → lines[3..6]
  EXPECT_TRUE(lines[3].find("p1001") != std::string::npos);
  EXPECT_TRUE(lines[4].find("p1002") != std::string::npos);
  EXPECT_TRUE(lines[5].find("p1003") != std::string::npos);
  EXPECT_TRUE(lines[6].find("p1004") != std::string::npos);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
