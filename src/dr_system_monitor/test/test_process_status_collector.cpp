/**
 * @file test_process_status_collector.cpp
 * @brief ProcessStatusCollector 重构后的单元测试
 * @details 测试增量异常检测、进程筛选策略（NEW+DELETED+ZOMBIE+Top10 ACTIVE）、
 *          内核线程处理、mergeResults去重等核心逻辑
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

// 由于 process_status_collector.cpp 使用了 extern void trim_end(std::string& s);
// 在测试环境中提供一个简单实现
void trim_end(std::string& s) {
  while (!s.empty() && (s.back() == ' ' || s.back() == '\n' || s.back() == '\r' || s.back() == '\t')) {
    s.pop_back();
  }
}

#include "collector/process_status_collector.h"

// ==================== Helper Functions ====================

static ProcessInfo makeProcess(int pid, const std::string& cmd, const std::string& state,
                               uint8_t lifecycle = LIFECYCLE_ACTIVE, double cpu_pct = 0.0, uint64_t rss_kb = 0) {
  ProcessInfo p;
  p.pid = pid;
  p.cmd = cmd;
  p.state = state;
  p.lifecycle = lifecycle;
  p.cpu_usage_pct = cpu_pct;
  p.rss_kb = rss_kb;
  return p;
}

static ProcessInfo makeProcessFull(int pid, const std::string& cmd, const std::string& state, uint8_t lifecycle,
                                   double cpu_pct, uint64_t rss_kb, uint32_t num_fds, uint32_t num_threads,
                                   uint64_t delta_minflt, uint64_t delta_majflt, uint64_t delta_ctx_vol,
                                   uint64_t delta_ctx_invol) {
  ProcessInfo p = makeProcess(pid, cmd, state, lifecycle, cpu_pct, rss_kb);
  p.num_fds = num_fds;
  p.num_threads = num_threads;
  p.delta_minflt = delta_minflt;
  p.delta_majflt = delta_majflt;
  p.delta_ctx_vol = delta_ctx_vol;
  p.delta_ctx_invol = delta_ctx_invol;
  return p;
}

// ==================== Test Fixture ====================

class ProcessStatusCollectorTest : public ::testing::Test {
 protected:
  // Access private static methods through friend class
  static bool callIsAnomalous(const ProcessInfo& proc) { return ProcessStatusCollector::isAnomalous(proc); }

  static ProcessRaw callDetectAnomalies(const ProcessRaw& processes) {
    return ProcessStatusCollector::detectAnomalies(processes);
  }

  static ProcessRaw callFilterNormalProcesses(const ProcessRaw& processes, int top_n_limit) {
    return ProcessStatusCollector::filterNormalProcesses(processes, top_n_limit);
  }

  static ProcessRaw callMergeResults(const ProcessRaw& anomalies, const ProcessRaw& normals, int max_total = 50) {
    return ProcessStatusCollector::mergeResults(anomalies, normals, max_total);
  }
};

// ==================== isAnomalous Tests ====================

/**
 * @brief 正常进程不应被标记为异常
 */
TEST_F(ProcessStatusCollectorTest, IsAnomalous_NormalProcess) {
  ProcessInfo p = makeProcess(100, "/usr/bin/app", "S");
  p.num_fds = 10;
  p.num_threads = 5;
  p.rss_kb = 1024;
  p.delta_minflt = 0;
  p.delta_majflt = 0;
  p.delta_ctx_vol = 0;
  p.delta_ctx_invol = 0;
  EXPECT_FALSE(callIsAnomalous(p));
}

/**
 * @brief 僵尸进程不再由 isAnomalous 检测（已独立处理）
 */
TEST_F(ProcessStatusCollectorTest, IsAnomalous_ZombieNotDetected) {
  ProcessInfo p = makeProcess(100, "/usr/bin/zombie", "Z");
  // All other metrics are normal
  p.num_fds = 0;
  p.num_threads = 1;
  p.rss_kb = 0;
  p.delta_minflt = 0;
  p.delta_majflt = 0;
  p.delta_ctx_vol = 0;
  p.delta_ctx_invol = 0;
  EXPECT_FALSE(callIsAnomalous(p)) << "Zombie processes should NOT be detected by isAnomalous anymore";
}

/**
 * @brief FD泄漏检测
 */
TEST_F(ProcessStatusCollectorTest, IsAnomalous_FdLeak) {
  ProcessInfo p = makeProcess(100, "/usr/bin/leaky", "S");
  p.num_fds = 501;  // > DEFAULT_FD_THRESHOLD (500)
  EXPECT_TRUE(callIsAnomalous(p));
}

/**
 * @brief 线程泄漏检测
 */
TEST_F(ProcessStatusCollectorTest, IsAnomalous_ThreadLeak) {
  ProcessInfo p = makeProcess(100, "/usr/bin/threaded", "S");
  p.num_threads = 101;  // > DEFAULT_THREAD_THRESHOLD (100)
  EXPECT_TRUE(callIsAnomalous(p));
}

/**
 * @brief 内存过高检测
 */
TEST_F(ProcessStatusCollectorTest, IsAnomalous_HighMemory) {
  ProcessInfo p = makeProcess(100, "/usr/bin/memhog", "S");
  p.rss_kb = 300ULL * 1024 * 1024 + 1;  // > DEFAULT_MEMORY_THRESHOLD_KB
  EXPECT_TRUE(callIsAnomalous(p));
}

/**
 * @brief 增量页面错误检测 - 使用delta值而非累计值
 */
TEST_F(ProcessStatusCollectorTest, IsAnomalous_DeltaPageFaults) {
  ProcessInfo p = makeProcess(100, "/usr/bin/pagefault", "S");
  // 累计值很高但delta值低 - 不应触发
  p.minflt = 100000;
  p.majflt = 100000;
  p.delta_minflt = 500;
  p.delta_majflt = 400;  // total delta = 900 < 1000
  EXPECT_FALSE(callIsAnomalous(p)) << "High accumulated but low delta should NOT trigger";

  // delta值超过阈值 - 应触发
  p.delta_minflt = 800;
  p.delta_majflt = 300;  // total delta = 1100 > 1000
  EXPECT_TRUE(callIsAnomalous(p)) << "High delta page faults should trigger";
}

/**
 * @brief 增量上下文切换检测 - 使用delta值而非累计值
 */
TEST_F(ProcessStatusCollectorTest, IsAnomalous_DeltaCtxSwitch) {
  ProcessInfo p = makeProcess(100, "/usr/bin/ctxswitch", "S");
  // 累计值很高但delta值低
  p.ctx_vol = 500000;
  p.ctx_invol = 500000;
  p.delta_ctx_vol = 2000;
  p.delta_ctx_invol = 2000;  // total delta = 4000 < 5000
  EXPECT_FALSE(callIsAnomalous(p));

  // delta值超过阈值
  p.delta_ctx_vol = 3000;
  p.delta_ctx_invol = 2500;  // total delta = 5500 > 5000
  EXPECT_TRUE(callIsAnomalous(p));
}

/**
 * @brief 首次采集delta=0，不会误判
 */
TEST_F(ProcessStatusCollectorTest, IsAnomalous_FirstCollectionSafe) {
  ProcessInfo p = makeProcess(100, "/usr/bin/newproc", "S");
  // 累计值超过旧阈值10000，但delta为0（首次采集）
  p.minflt = 50000;
  p.majflt = 50000;
  p.ctx_vol = 100000;
  p.ctx_invol = 100000;
  p.delta_minflt = 0;
  p.delta_majflt = 0;
  p.delta_ctx_vol = 0;
  p.delta_ctx_invol = 0;
  EXPECT_FALSE(callIsAnomalous(p)) << "First collection with delta=0 should NOT trigger anomaly";
}

// ==================== detectAnomalies Tests ====================

/**
 * @brief 检测异常进程集合
 */
TEST_F(ProcessStatusCollectorTest, DetectAnomalies_Mixed) {
  ProcessRaw procs;
  // Normal process
  procs.push_back(makeProcessFull(1, "normal", "S", LIFECYCLE_ACTIVE, 1.0, 1024, 10, 5, 0, 0, 0, 0));
  // FD leak
  procs.push_back(makeProcessFull(2, "fdleak", "S", LIFECYCLE_ACTIVE, 1.0, 1024, 501, 5, 0, 0, 0, 0));
  // High delta page faults
  procs.push_back(makeProcessFull(3, "pagefault", "S", LIFECYCLE_ACTIVE, 1.0, 1024, 10, 5, 800, 300, 0, 0));
  // Normal high-CPU (not anomalous)
  procs.push_back(makeProcessFull(4, "highcpu", "S", LIFECYCLE_ACTIVE, 90.0, 1024, 10, 5, 0, 0, 0, 0));

  auto anomalies = callDetectAnomalies(procs);
  ASSERT_EQ(anomalies.size(), 2u);

  std::set<int> anomaly_pids;
  for (const auto& a : anomalies) {
    anomaly_pids.insert(a.pid);
  }
  EXPECT_TRUE(anomaly_pids.count(2)) << "FD leak should be detected";
  EXPECT_TRUE(anomaly_pids.count(3)) << "High delta page faults should be detected";
}

// ==================== filterNormalProcesses Tests ====================

/**
 * @brief TopN筛选 - CPU和内存前N合并去重
 */
TEST_F(ProcessStatusCollectorTest, FilterNormal_TopN) {
  ProcessRaw procs;
  // Create 20 processes with varying CPU and memory
  for (int i = 1; i <= 20; i++) {
    auto p = makeProcess(i, "proc_" + std::to_string(i), "S", LIFECYCLE_ACTIVE,
                         static_cast<double>(i),           // CPU: 1% ~ 20%
                         static_cast<uint64_t>(i) * 100);  // RSS: 100 ~ 2000 KB
    procs.push_back(p);
  }

  auto result = callFilterNormalProcesses(procs, 5);

  // Should contain top 5 by CPU (PID 16-20) merged with top 5 by memory (PID 16-20)
  // In this case they overlap completely, so result should be 5
  EXPECT_LE(result.size(), 10u);  // At most 2*N
  EXPECT_GE(result.size(), 5u);   // At least N (from one metric)

  // Verify high-resource processes are included
  std::set<int> result_pids;
  for (const auto& p : result) {
    result_pids.insert(p.pid);
  }
  EXPECT_TRUE(result_pids.count(20)) << "Highest CPU/memory process should be included";
  EXPECT_TRUE(result_pids.count(19)) << "Second highest should be included";
}

/**
 * @brief TopN筛选 - CPU和内存不同Top
 */
TEST_F(ProcessStatusCollectorTest, FilterNormal_DifferentTopCpuAndMem) {
  ProcessRaw procs;
  // High CPU but low memory
  procs.push_back(makeProcess(1, "highcpu", "S", LIFECYCLE_ACTIVE, 95.0, 100));
  // Low CPU but high memory
  procs.push_back(makeProcess(2, "highmem", "S", LIFECYCLE_ACTIVE, 1.0, 999999));
  // Medium both
  procs.push_back(makeProcess(3, "medium", "S", LIFECYCLE_ACTIVE, 50.0, 50000));

  auto result = callFilterNormalProcesses(procs, 2);

  std::set<int> result_pids;
  for (const auto& p : result) {
    result_pids.insert(p.pid);
  }
  // All three should be present: PID 1 (top CPU), PID 2 (top mem), PID 3 (second in both)
  EXPECT_TRUE(result_pids.count(1)) << "High CPU process should be included";
  EXPECT_TRUE(result_pids.count(2)) << "High memory process should be included";
}

/**
 * @brief 空输入处理
 */
TEST_F(ProcessStatusCollectorTest, FilterNormal_Empty) {
  ProcessRaw procs;
  auto result = callFilterNormalProcesses(procs, 10);
  EXPECT_TRUE(result.empty());
}

// ==================== mergeResults Tests ====================

/**
 * @brief 合并去重 - 异常优先
 */
TEST_F(ProcessStatusCollectorTest, MergeResults_AnomalyPriority) {
  ProcessRaw anomalies;
  anomalies.push_back(makeProcess(1, "anomaly1", "S"));
  anomalies.push_back(makeProcess(2, "anomaly2", "S"));

  ProcessRaw normals;
  normals.push_back(makeProcess(2, "anomaly2", "S"));  // Duplicate
  normals.push_back(makeProcess(3, "normal1", "S"));
  normals.push_back(makeProcess(4, "normal2", "S"));

  auto result = callMergeResults(anomalies, normals, 10);

  // Should have 4 unique PIDs
  ASSERT_EQ(result.size(), 4u);

  // Anomalies should come first
  EXPECT_EQ(result[0].pid, 1);
  EXPECT_EQ(result[1].pid, 2);
}

/**
 * @brief 合并去重 - 受限于max_total
 */
TEST_F(ProcessStatusCollectorTest, MergeResults_MaxTotalLimit) {
  ProcessRaw anomalies;
  for (int i = 1; i <= 5; i++) {
    anomalies.push_back(makeProcess(i, "anomaly_" + std::to_string(i), "S"));
  }

  ProcessRaw normals;
  for (int i = 6; i <= 15; i++) {
    normals.push_back(makeProcess(i, "normal_" + std::to_string(i), "S"));
  }

  auto result = callMergeResults(anomalies, normals, 10);

  // Should be limited to 10
  EXPECT_EQ(result.size(), 10u);

  // First 5 should be anomalies
  for (int i = 0; i < 5; i++) {
    EXPECT_EQ(result[i].pid, i + 1);
  }
}

// ==================== Kernel Thread Behavior Tests ====================

/**
 * @brief 低资源内核线程不进入TopN
 */
TEST_F(ProcessStatusCollectorTest, KernelThread_LowResourceExcluded) {
  ProcessRaw procs;
  // Kernel threads with very low resources
  procs.push_back(makeProcess(11, "ksoftirqd/0", "S", LIFECYCLE_ACTIVE, 0.0, 0));
  procs.push_back(makeProcess(12, "rcu_sched", "I", LIFECYCLE_ACTIVE, 0.0, 0));
  procs.push_back(makeProcess(13, "kworker/0:0", "I", LIFECYCLE_ACTIVE, 0.0, 0));

  // User processes with higher resources
  for (int i = 100; i < 110; i++) {
    procs.push_back(makeProcess(i, "/usr/bin/app_" + std::to_string(i), "S", LIFECYCLE_ACTIVE,
                                static_cast<double>(i - 99), static_cast<uint64_t>(i - 99) * 1000));
  }

  auto result = callFilterNormalProcesses(procs, 5);

  std::set<int> result_pids;
  for (const auto& p : result) {
    result_pids.insert(p.pid);
  }

  // Kernel threads should NOT be in top 5 (they have 0 CPU and 0 memory)
  EXPECT_FALSE(result_pids.count(11)) << "Low resource ksoftirqd should not be in TopN";
  EXPECT_FALSE(result_pids.count(12)) << "Low resource rcu_sched should not be in TopN";
  EXPECT_FALSE(result_pids.count(13)) << "Low resource kworker should not be in TopN";
}

/**
 * @brief 高资源内核线程应进入TopN
 */
TEST_F(ProcessStatusCollectorTest, KernelThread_HighResourceIncluded) {
  ProcessRaw procs;
  // Kernel thread with high CPU (e.g., kworker doing heavy IO)
  procs.push_back(makeProcess(11, "kworker/0:0-events", "R", LIFECYCLE_ACTIVE, 85.0, 0));

  // Regular processes with lower CPU
  for (int i = 100; i < 105; i++) {
    procs.push_back(makeProcess(i, "/usr/bin/app_" + std::to_string(i), "S", LIFECYCLE_ACTIVE, 5.0, 50000));
  }

  auto result = callFilterNormalProcesses(procs, 5);

  std::set<int> result_pids;
  for (const auto& p : result) {
    result_pids.insert(p.pid);
  }

  EXPECT_TRUE(result_pids.count(11)) << "High CPU kernel thread should be in TopN";
}

// ==================== Process Category Separation Tests ====================

/**
 * @brief 验证进程分类逻辑：NEW + DELETED + ZOMBIE + ACTIVE(TopN)
 * 注意：这是对分类逻辑的模拟测试，不直接调用 collectFiltered
 * （collectFiltered 需要 /proc 文件系统）
 */
TEST_F(ProcessStatusCollectorTest, CategorySeparation_Logic) {
  // Simulate what collectFiltered does in Step 4
  ProcessRaw current;
  current.push_back(makeProcess(1, "new_app", "S", LIFECYCLE_NEW, 1.0, 100));
  current.push_back(makeProcess(2, "zombie_app", "Z", LIFECYCLE_ACTIVE, 0.0, 0));
  current.push_back(makeProcess(3, "active_high_cpu", "R", LIFECYCLE_ACTIVE, 90.0, 50000));
  current.push_back(makeProcess(4, "active_low", "S", LIFECYCLE_ACTIVE, 0.1, 100));
  current.push_back(makeProcess(5, "new_zombie", "Z", LIFECYCLE_NEW, 0.0, 0));

  // Separate by category (same logic as collectFiltered Step 4)
  ProcessRaw new_procs, zombie_procs, active_procs;
  for (const auto& p : current) {
    if (p.lifecycle == LIFECYCLE_NEW) {
      new_procs.push_back(p);
    } else if (p.state == "Z") {
      zombie_procs.push_back(p);
    } else {
      active_procs.push_back(p);
    }
  }

  // NEW processes: PID 1 and PID 5 (even though PID 5 is zombie, NEW takes priority)
  EXPECT_EQ(new_procs.size(), 2u);
  EXPECT_EQ(new_procs[0].pid, 1);
  EXPECT_EQ(new_procs[1].pid, 5);

  // ZOMBIE processes: PID 2 (PID 5 is already in NEW)
  EXPECT_EQ(zombie_procs.size(), 1u);
  EXPECT_EQ(zombie_procs[0].pid, 2);

  // ACTIVE processes: PID 3 and PID 4
  EXPECT_EQ(active_procs.size(), 2u);
}

/**
 * @brief 验证最终组装顺序：NEW + DELETED + ZOMBIE + filtered_active
 */
TEST_F(ProcessStatusCollectorTest, AssemblyOrder) {
  ProcessRaw new_procs;
  new_procs.push_back(makeProcess(1, "new1", "S", LIFECYCLE_NEW));
  new_procs.push_back(makeProcess(2, "new2", "S", LIFECYCLE_NEW));

  ProcessRaw deleted_procs;
  auto del = makeProcess(3, "deleted1", "X", LIFECYCLE_DELETED);
  deleted_procs.push_back(del);

  ProcessRaw zombie_procs;
  zombie_procs.push_back(makeProcess(4, "zombie1", "Z", LIFECYCLE_ACTIVE));

  ProcessRaw filtered_active;
  filtered_active.push_back(makeProcess(5, "active1", "S", LIFECYCLE_ACTIVE));
  filtered_active.push_back(makeProcess(6, "active2", "S", LIFECYCLE_ACTIVE));

  // Assemble (same as collectFiltered Step 6)
  ProcessRaw result;
  result.insert(result.end(), new_procs.begin(), new_procs.end());
  result.insert(result.end(), deleted_procs.begin(), deleted_procs.end());
  result.insert(result.end(), zombie_procs.begin(), zombie_procs.end());
  result.insert(result.end(), filtered_active.begin(), filtered_active.end());

  ASSERT_EQ(result.size(), 6u);
  // Order: NEW(1,2) + DELETED(3) + ZOMBIE(4) + ACTIVE(5,6)
  EXPECT_EQ(result[0].pid, 1);
  EXPECT_EQ(result[0].lifecycle, LIFECYCLE_NEW);
  EXPECT_EQ(result[1].pid, 2);
  EXPECT_EQ(result[1].lifecycle, LIFECYCLE_NEW);
  EXPECT_EQ(result[2].pid, 3);
  EXPECT_EQ(result[2].lifecycle, LIFECYCLE_DELETED);
  EXPECT_EQ(result[3].pid, 4);
  EXPECT_EQ(result[3].state, "Z");
  EXPECT_EQ(result[4].pid, 5);
  EXPECT_EQ(result[4].lifecycle, LIFECYCLE_ACTIVE);
  EXPECT_EQ(result[5].pid, 6);
}

// ==================== ACTIVE TopN Limit Tests ====================

/**
 * @brief 大量ACTIVE进程时，filtered_active应限制在top_n_limit内
 */
TEST_F(ProcessStatusCollectorTest, ActiveTopN_Limit) {
  ProcessRaw active_procs;
  for (int i = 1; i <= 50; i++) {
    active_procs.push_back(makeProcess(i, "proc_" + std::to_string(i), "S", LIFECYCLE_ACTIVE, static_cast<double>(i),
                                       static_cast<uint64_t>(i) * 100));
  }

  int top_n_limit = 10;
  ProcessRaw anomalies = callDetectAnomalies(active_procs);
  ProcessRaw normals = callFilterNormalProcesses(active_procs, top_n_limit);
  ProcessRaw filtered = callMergeResults(anomalies, normals, top_n_limit);

  // No anomalies, so filtered should contain top 10 by resources
  EXPECT_LE(filtered.size(), static_cast<size_t>(top_n_limit));

  // Verify highest resource processes are included
  std::set<int> filtered_pids;
  for (const auto& p : filtered) {
    filtered_pids.insert(p.pid);
  }
  EXPECT_TRUE(filtered_pids.count(50)) << "Highest resource process should be in filtered";
  EXPECT_TRUE(filtered_pids.count(49)) << "Second highest should be in filtered";
}

/**
 * @brief 当异常进程数量超过top_n_limit时的行为
 */
TEST_F(ProcessStatusCollectorTest, ActiveTopN_ManyAnomalies) {
  ProcessRaw active_procs;
  // Create 15 anomalous processes (FD leak)
  for (int i = 1; i <= 15; i++) {
    auto p = makeProcess(i, "leaky_" + std::to_string(i), "S", LIFECYCLE_ACTIVE, static_cast<double>(i), 1024);
    p.num_fds = 501;  // Anomalous
    active_procs.push_back(p);
  }
  // Create 5 normal processes
  for (int i = 16; i <= 20; i++) {
    active_procs.push_back(
        makeProcess(i, "normal_" + std::to_string(i), "S", LIFECYCLE_ACTIVE, static_cast<double>(i), 1024));
  }

  int top_n_limit = 10;
  ProcessRaw anomalies = callDetectAnomalies(active_procs);
  ProcessRaw normals = callFilterNormalProcesses(active_procs, top_n_limit);
  ProcessRaw filtered = callMergeResults(anomalies, normals, top_n_limit);

  // Should be limited to 10 even with 15 anomalies
  EXPECT_EQ(filtered.size(), static_cast<size_t>(top_n_limit));
}
