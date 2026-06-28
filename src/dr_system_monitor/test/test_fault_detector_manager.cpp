/**
 * @file test_fault_detector_manager.cpp
 * @brief 故障检测器管理器单元测试
 */

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

#include "dem/common.hpp"
#include "detector/fault_detector_manager.hpp"

using namespace drdds;
using CPUStatus = drdds::msg::CPUStatus;
using MemoryStatus = drdds::msg::MemoryStatus;
using FaultEvent = drdds::msg::FaultEvent;

class FaultDetectorManagerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    manager_ = std::make_shared<FaultDetectorManager>();
    manager_->init();  // 初始化检测器
  }

  void TearDown() override { manager_.reset(); }

  /**
   * @brief 创建CPU检测器配置
   */
  std::vector<FaultCfgItem> createCPUConfig() {
    std::vector<FaultCfgItem> config;

    // cpu_temp_high: 动态严重程度(warn/error)
    {
      FaultCfgItem item;
      item.name = "cpu_temp_high";
      item.code = static_cast<uint32_t>(FaultCode::CPU_TEMP_HIGH);
      item.severity = Severity::WARN;
      FaultCondition cond;
      cond.strategy = "thresholds";
      cond.direction = ThresholdType::GREATER_IS_WORSE;
      cond.values = {{Severity::WARN, 70}, {Severity::ERROR, 90}};
      cond.hysteresis = 5.0;
      cond.confirm_count = 1;
      item.conditions.push_back(cond);
      config.push_back(item);
    }

    // cpu_usage_high: 动态严重程度(warn/error)
    {
      FaultCfgItem item;
      item.name = "cpu_usage_high";
      item.code = static_cast<uint32_t>(FaultCode::CPU_USAGE_HIGH);
      item.severity = Severity::WARN;
      FaultCondition cond;
      cond.strategy = "thresholds";
      cond.direction = ThresholdType::GREATER_IS_WORSE;
      cond.values = {{Severity::WARN, 70}, {Severity::ERROR, 90}};
      cond.hysteresis = 10.0;
      cond.confirm_count = 1;
      item.conditions.push_back(cond);
      config.push_back(item);
    }

    return config;
  }

  /**
   * @brief 创建内存检测器配置
   */
  std::vector<FaultCfgItem> createMemoryConfig() {
    std::vector<FaultCfgItem> config;

    // memory_available_low: 动态严重程度(warn/error)
    {
      FaultCfgItem item;
      item.name = "memory_available_low";
      item.code = static_cast<uint32_t>(FaultCode::MEM_AVAILABLE_LOW);
      item.severity = Severity::WARN;
      FaultCondition cond;
      cond.strategy = "thresholds";
      cond.direction = ThresholdType::LESS_IS_WORSE;
      cond.values = {{Severity::WARN, 102400.0}};  // 100MB
      cond.hysteresis = 51200.0;                   // 50MB
      cond.confirm_count = 1;
      item.conditions.push_back(cond);
      config.push_back(item);
    }

    return config;
  }

  std::shared_ptr<FaultDetectorManager> manager_;
};

// ========== 基础功能测试 ==========

/**
 * @brief 测试管理器初始化
 */
TEST_F(FaultDetectorManagerTest, Initialization) { ASSERT_NE(manager_, nullptr); }

/**
 * @brief 测试空配置 - 无检测器创建
 */
TEST_F(FaultDetectorManagerTest, EmptyConfig) {
  std::vector<FaultCfgItem> config;
  manager_->configure(config);

  // 验证空配置不会崩溃
  auto cpu_msg = std::make_shared<CPUStatus>();
  cpu_msg->soc_id("CPU_001");
  cpu_msg->package_temp(50);
  cpu_msg->avg_util(30);

  auto events = manager_->detect("/cpu_status", cpu_msg);
  EXPECT_EQ(events.size(), (size_t)0);
}

// ========== 多检测器测试 ==========

/**
 * @brief 测试多检测器配置 - CPU + Memory
 */
TEST_F(FaultDetectorManagerTest, MultipleDetectorsConfig) {
  // 配置CPU检测器
  auto cpu_config = createCPUConfig();

  // 配置内存检测器
  auto mem_config = createMemoryConfig();

  // 合并配置到一个数组
  std::vector<FaultCfgItem> all_config;
  all_config.insert(all_config.end(), cpu_config.begin(), cpu_config.end());
  all_config.insert(all_config.end(), mem_config.begin(), mem_config.end());

  manager_->configure(all_config);

  // 验证CPU检测正常
  auto cpu_msg = std::make_shared<CPUStatus>();
  cpu_msg->soc_id("CPU_001");
  cpu_msg->package_temp(50);
  cpu_msg->temps({45, 48, 46});
  cpu_msg->avg_util(30);
  cpu_msg->util({25, 30, 35});
  cpu_msg->cur_freq_khz({2400, 2400, 2400});
  cpu_msg->hw_max_freq_khz({3000, 3000, 3000});
  cpu_msg->hw_min_freq_khz({1000, 1000, 1000});

  auto cpu_events = manager_->detect("/cpu_status", cpu_msg);
  EXPECT_EQ(cpu_events.size(), (size_t)0);

  // 验证内存检测正常
  auto mem_msg = std::make_shared<MemoryStatus>();
  mem_msg->soc_id("CPU_001");
  mem_msg->mem_available_kb(200000);
  mem_msg->mem_total_kb(2000000);

  auto mem_events = manager_->detect("/memory_status", mem_msg);
  EXPECT_EQ(mem_events.size(), (size_t)0);
}

// ========== 故障检测场景测试 ==========

/**
 * @brief 测试CPU温度过高故障检测
 */
TEST_F(FaultDetectorManagerTest, CPUHighTemperatureFault) {
  auto config = createCPUConfig();
  manager_->configure(config);

  // 发送高温消息
  auto cpu_msg = std::make_shared<CPUStatus>();
  cpu_msg->soc_id("CPU_001");
  cpu_msg->package_temp(96);  // 96°C 超过90°C阈值
  cpu_msg->temps({90, 92, 91});
  cpu_msg->avg_util(30);
  cpu_msg->util({25, 30, 35});
  cpu_msg->cur_freq_khz({2400, 2400, 2400});
  cpu_msg->hw_max_freq_khz({3000, 3000, 3000});
  cpu_msg->hw_min_freq_khz({1000, 1000, 1000});

  auto events = manager_->detect("/cpu_status", cpu_msg);

  EXPECT_GT(events.size(), (size_t)0);
  EXPECT_FALSE(events.empty());

  // 验证温度故障事件
  bool found_temp_fault = false;
  for (const auto& event : events) {
    if (event.name() == "cpu_temp_high") {
      found_temp_fault = true;
      EXPECT_EQ(event.type(), FaultType::START);
      EXPECT_EQ(event.severities().front(), Severity::ERROR);
      EXPECT_EQ(event.code(), FaultCode::CPU_TEMP_HIGH);
    }
  }
  EXPECT_TRUE(found_temp_fault);
}

/**
 * @brief 测试CPU使用率过高故障检测
 */
TEST_F(FaultDetectorManagerTest, CPUHighUsageFault) {
  auto config = createCPUConfig();
  manager_->configure(config);

  // 发送高使用率消息
  auto cpu_msg = std::make_shared<CPUStatus>();
  cpu_msg->soc_id("CPU_001");
  cpu_msg->package_temp(60);
  cpu_msg->temps({55, 58, 56});
  cpu_msg->avg_util(92);  // 92% 超过90%阈值
  cpu_msg->util({90, 95, 96});
  cpu_msg->cur_freq_khz({2400, 2400, 2400});
  cpu_msg->hw_max_freq_khz({3000, 3000, 3000});
  cpu_msg->hw_min_freq_khz({1000, 1000, 1000});

  auto events = manager_->detect("/cpu_status", cpu_msg);

  EXPECT_GT(events.size(), (size_t)0);

  // 验证使用率故障事件
  bool found_usage_fault = false;
  for (const auto& event : events) {
    if (event.name() == "cpu_usage_high") {
      found_usage_fault = true;
      EXPECT_EQ(event.severities().front(), Severity::ERROR);
    }
  }
  EXPECT_TRUE(found_usage_fault);
}

/**
 * @brief 测试未知Topic检测 - 返回空结果
 */
TEST_F(FaultDetectorManagerTest, UnknownTopic) {
  auto config = createCPUConfig();
  manager_->configure(config);

  // 尝试检测未知topic
  auto cpu_msg = std::make_shared<CPUStatus>();
  cpu_msg->soc_id("CPU_001");
  cpu_msg->package_temp(96);

  auto events = manager_->detect("/unknown_topic", cpu_msg);
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty());
}

/**
 * @brief 测试不支持的检测器类型
 */
TEST_F(FaultDetectorManagerTest, UnsupportedDetectorType) {
  std::vector<FaultCfgItem> config;
  FaultCfgItem fault;
  fault.name = "test_fault";
  fault.code = 0x0001;
  fault.severity = Severity::ERROR;
  FaultCondition cond;
  cond.strategy = "thresholds";
  cond.direction = ThresholdType::GREATER_IS_WORSE;
  cond.values = {{Severity::ERROR, 50}};
  cond.confirm_count = 1;
  fault.conditions.push_back(cond);
  config.push_back(fault);

  // 不应该崩溃，应该忽略不支持的检测器
  manager_->configure(config);

  // 验证返回空结果
  std::shared_ptr<void> null_msg = nullptr;
  auto events = manager_->detect("/unsupported_topic", null_msg);
  EXPECT_EQ(events.size(), (size_t)0);
}

// ========== 线程安全测试 ==========

/**
 * @brief 测试多线程并发检测
 */
TEST_F(FaultDetectorManagerTest, ConcurrentDetection) {
  auto config = createCPUConfig();
  manager_->configure(config);

  std::vector<std::thread> threads;
  std::vector<std::vector<FaultEvent>> results(10);

  // 创建10个线程同时进行检测
  // 使用不同的soc_id避免状态混乱，使用明确的正常值保证无故障
  for (int i = 0; i < 10; ++i) {
    threads.emplace_back([this, i, &results]() {
      auto cpu_msg = std::make_shared<CPUStatus>();
      cpu_msg->soc_id("CPU_" + std::to_string(i));  // 使用不同的资源ID
      cpu_msg->package_temp(50);                    // 固定正常温度
      cpu_msg->temps({45, 48, 46});
      cpu_msg->avg_util(30);
      cpu_msg->util({25, 30, 35});
      cpu_msg->cur_freq_khz({2400, 2400, 2400});
      cpu_msg->hw_max_freq_khz({3000, 3000, 3000});
      cpu_msg->hw_min_freq_khz({1000, 1000, 1000});

      results[i] = manager_->detect("/cpu_status", cpu_msg);
    });
  }

  // 等待所有线程完成
  for (auto& t : threads) {
    t.join();
  }

  // 验证所有线程都成功完成，没有崩溃
  for (const auto& events : results) {
    EXPECT_EQ(events.size(), (size_t)0);  // 正常温度应该无故障
  }
}

/**
 * @brief 测试多线程并发配置和检测
 */
TEST_F(FaultDetectorManagerTest, ConcurrentConfigureAndDetect) {
  std::atomic<bool> configured{false};
  std::vector<std::thread> threads;
  std::vector<std::vector<FaultEvent>> results(5);

  // 配置线程
  threads.emplace_back([this, &configured]() {
    auto config = createCPUConfig();
    manager_->configure(config);
    configured = true;
  });

  // 检测线程（可能在配置完成前就开始）
  for (int i = 0; i < 5; ++i) {
    threads.emplace_back([this, i, &configured, &results]() {
      // 等待配置完成
      while (!configured) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }

      auto cpu_msg = std::make_shared<CPUStatus>();
      cpu_msg->soc_id("CPU_001");
      cpu_msg->package_temp(50);
      cpu_msg->temps({45, 48, 46});
      cpu_msg->avg_util(30);
      cpu_msg->util({25, 30, 35});
      cpu_msg->cur_freq_khz({2400, 2400, 2400});
      cpu_msg->hw_max_freq_khz({3000, 3000, 3000});
      cpu_msg->hw_min_freq_khz({1000, 1000, 1000});

      results[i] = manager_->detect("/cpu_status", cpu_msg);
    });
  }

  // 等待所有线程完成
  for (auto& t : threads) {
    t.join();
  }

  // 验证所有检测都成功完成
  for (const auto& events : results) {
    EXPECT_EQ(events.size(), (size_t)0);
  }
}

// ========== 边界条件测试 ==========

/**
 * @brief 测试空消息检测
 */
TEST_F(FaultDetectorManagerTest, NullMessageDetection) {
  auto config = createCPUConfig();
  manager_->configure(config);

  std::shared_ptr<void> null_msg = nullptr;
  auto events = manager_->detect("/cpu_status", null_msg);

  EXPECT_EQ(events.size(), (size_t)0);
}

/**
 * @brief 测试故障恢复场景
 */
TEST_F(FaultDetectorManagerTest, FaultRecovery) {
  auto config = createCPUConfig();
  manager_->configure(config);

  // 第一次：高温触发故障
  auto cpu_msg = std::make_shared<CPUStatus>();
  cpu_msg->soc_id("CPU_001");
  cpu_msg->package_temp(96);  // 96°C error
  cpu_msg->temps({90, 92, 91});
  cpu_msg->avg_util(30);
  cpu_msg->util({25, 30, 35});
  cpu_msg->cur_freq_khz({2400, 2400, 2400});
  cpu_msg->hw_max_freq_khz({3000, 3000, 3000});
  cpu_msg->hw_min_freq_khz({1000, 1000, 1000});

  auto events1 = manager_->detect("/cpu_status", cpu_msg);
  EXPECT_EQ(events1.size(), (size_t)1);
  EXPECT_EQ(events1[0].type(), FaultType::START);
  EXPECT_EQ(events1[0].severities().front(), Severity::ERROR);
  EXPECT_EQ(events1[0].code(), FaultCode::CPU_TEMP_HIGH);

  // 第二次：温度恢复正常
  auto cpu_msg2 = std::make_shared<CPUStatus>(*cpu_msg);
  cpu_msg2->package_temp(60);  // 60°C 正常
  cpu_msg2->temps({55, 58, 56});

  auto events2 = manager_->detect("/cpu_status", cpu_msg2);
  EXPECT_EQ(events2.size(), (size_t)1);
  EXPECT_EQ(events2[0].type(), FaultType::STOP);
  EXPECT_EQ(events2[0].name(), "cpu_temp_high");
}

/**
 * @brief 测试多指标同时故障
 */
TEST_F(FaultDetectorManagerTest, MultipleFaultsSimultaneous) {
  auto config = createCPUConfig();
  manager_->configure(config);

  // 触发温度和使用率同时故障
  auto cpu_msg = std::make_shared<CPUStatus>();
  cpu_msg->soc_id("CPU_001");
  cpu_msg->package_temp(96);  // 96°C error
  cpu_msg->temps({90, 92, 91});
  cpu_msg->avg_util(92);  // 92% error
  cpu_msg->util({90, 95, 96});
  cpu_msg->cur_freq_khz({2400, 2400, 2400});
  cpu_msg->hw_max_freq_khz({3000, 3000, 3000});
  cpu_msg->hw_min_freq_khz({1000, 1000, 1000});

  auto events = manager_->detect("/cpu_status", cpu_msg);

  EXPECT_EQ(events.size(), (size_t)2);  // 应该有2个故障事件

  // 验证两个故障都存在
  bool found_temp = false, found_usage = false;
  for (const auto& event : events) {
    if (event.name() == "cpu_temp_high") found_temp = true;
    if (event.name() == "cpu_usage_high") found_usage = true;
  }
  EXPECT_TRUE(found_temp);
  EXPECT_TRUE(found_usage);
}

/**
 * @brief 测试配置覆盖场景 - 重新配置检测器
 */
TEST_F(FaultDetectorManagerTest, ReconfigureDetector) {
  // 初始配置
  auto config1 = createCPUConfig();
  manager_->configure(config1);

  // 验证初始配置正常工作
  auto cpu_msg = std::make_shared<CPUStatus>();
  cpu_msg->soc_id("CPU_001");
  cpu_msg->package_temp(50);
  cpu_msg->avg_util(30);

  auto events1 = manager_->detect("/cpu_status", cpu_msg);
  EXPECT_EQ(events1.size(), (size_t)0);

  // 重新配置 - 修改阈值
  std::vector<FaultCfgItem> config2;
  FaultCfgItem new_rule;
  new_rule.name = "cpu_temp_high";
  new_rule.code = static_cast<uint32_t>(FaultCode::CPU_TEMP_HIGH);
  new_rule.severity = Severity::WARN;
  FaultCondition cond;
  cond.strategy = "thresholds";
  cond.direction = ThresholdType::GREATER_IS_WORSE;
  cond.values = {{Severity::WARN, 50}, {Severity::ERROR, 70}};  // 更低的阈值
  cond.hysteresis = 5.0;
  cond.confirm_count = 1;
  new_rule.conditions.push_back(cond);
  config2.push_back(new_rule);

  manager_->configure(config2);

  // 现在60°C应该触发warn（50 < 60 < 70）
  auto cpu_msg2 = std::make_shared<CPUStatus>(*cpu_msg);
  cpu_msg2->package_temp(60);

  auto events2 = manager_->detect("/cpu_status", cpu_msg2);
  EXPECT_GT(events2.size(), (size_t)0);

  // 验证是warn级别
  bool found_warn = false;
  for (const auto& event : events2) {
    if (event.name() == "cpu_temp_high" && event.severities().front() == Severity::WARN) {
      found_warn = true;
    }
  }
  EXPECT_TRUE(found_warn);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
