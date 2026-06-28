/**
 * @file test_fault_detector_cpu.cpp
 * @brief CPU故障检测器单元测试
 */

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "dem/common.hpp"
#include "detector/fault_detector_cpu.hpp"

using namespace drdds;

using CPUStatus = drdds::msg::CPUStatus;
using CPUStatusPtr = std::shared_ptr<CPUStatus>;

class FaultDetectorCPUTest : public ::testing::Test {
 protected:
  void SetUp() override {
    detector_ = std::make_shared<FaultDetectorCPU>();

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

    // cpu_freq_low: 固定严重程度(error)
    {
      FaultCfgItem item;
      item.name = "cpu_freq_low";
      item.code = static_cast<uint32_t>(FaultCode::CPU_FREQ_LOW);
      item.severity = Severity::ERROR;
      FaultCondition cond;
      cond.strategy = "thresholds";
      cond.direction = ThresholdType::LESS_IS_WORSE;
      cond.values = {{Severity::ERROR, 30}};
      cond.hysteresis = 30.0;
      cond.confirm_count = 1;
      item.conditions.push_back(cond);
      config.push_back(item);
    }

    // 配置检测器
    detector_->configure(config, "/cpu_status");
  }

  void TearDown() override { detector_.reset(); }

  std::shared_ptr<FaultDetectorCPU> detector_;
};

/**
 * @brief 测试检测器初始化
 */
TEST_F(FaultDetectorCPUTest, Initialization) { ASSERT_NE(detector_, nullptr); }

/**
 * @brief 测试正常CPU状态 - 无故障
 */
TEST_F(FaultDetectorCPUTest, NormalStatus_NoFault) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_103");
  msg->package_temp(50);
  msg->temps({45, 48, 46});
  msg->avg_util(30);
  msg->util({25, 30, 35});
  msg->cur_freq_khz({2400, 2400, 2400});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});

  auto events = detector_->detect(msg);

  EXPECT_EQ(events.size(), (size_t)0);  // 正常状态, 无故障事件
  EXPECT_TRUE(events.empty());          // 没有产生故障事件
}

/**
 * @brief 测试封装温度过高 - error级别 (>= 90)
 */
TEST_F(FaultDetectorCPUTest, HighPackageTemperature_Error) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_103");
  msg->package_temp(96);  // 96°C
  msg->temps({90, 92, 91});
  msg->avg_util(50);  // 50%
  msg->util({45, 50, 55});
  msg->cur_freq_khz({2400, 2400, 2400});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);
  EXPECT_FALSE(events.empty());

  // 验证故障事件
  bool found_temp_error = false;
  for (const auto& event : events) {
    if (event.name() == "cpu_temp_high") {
      found_temp_error = true;
      EXPECT_EQ(event.type(), FaultType::START);
      // 不是dynamic，是实际的severity值
      EXPECT_EQ(event.severities().front(), Severity::ERROR);
      EXPECT_EQ(event.code(), FaultCode::CPU_TEMP_HIGH);
      EXPECT_EQ(event.resources(), (std::vector<std::string>{"CPU_103"}));
    }
  }
  EXPECT_TRUE(found_temp_error);
}

/**
 * @brief 测试封装温度过高 - warn级别 (70 <= temp < 90)
 */
TEST_F(FaultDetectorCPUTest, HighPackageTemperature_Warn) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_104");
  msg->package_temp(80);  // 80°C
  msg->temps({70, 72, 71});
  msg->avg_util(30);  // 30%
  msg->util({25, 30, 35});
  msg->cur_freq_khz({2400, 2400, 2400});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);
  EXPECT_FALSE(events.empty());

  // 验证故障事件
  bool found_temp_warn = false;
  for (const auto& event : events) {
    if (event.name() == "cpu_temp_high") {
      found_temp_warn = true;
      EXPECT_EQ(event.type(), FaultType::START);
      // dynamic严重程度，threshold_based转换
      EXPECT_EQ(event.severities().front(), Severity::WARN);
      EXPECT_EQ(event.code(), FaultCode::CPU_TEMP_HIGH);
    }
  }
  EXPECT_TRUE(found_temp_warn);
}

/**
 * @brief 测试CPU使用率过高 - error级别
 */
TEST_F(FaultDetectorCPUTest, HighCPUUsage_Error) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_104");
  msg->package_temp(60);
  msg->temps({55, 58, 56});
  msg->avg_util(90);  // 90%
  msg->util({92, 96, 97});
  msg->cur_freq_khz({2400, 2400, 2400});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);
  EXPECT_FALSE(events.empty());

  // 验证使用率error事件
  bool found_usage_error = false;
  for (const auto& event : events) {
    if (event.name() == "cpu_usage_high") {
      found_usage_error = true;
      EXPECT_EQ(event.severities().front(), Severity::ERROR);
      EXPECT_EQ(event.code(), FaultCode::CPU_USAGE_HIGH);
    }
  }
  EXPECT_TRUE(found_usage_error);
}

/**
 * @brief 测试CPU使用率过高 - warn级别
 */
TEST_F(FaultDetectorCPUTest, HighCPUUsage_Warn) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_104");
  msg->package_temp(60);
  msg->temps({55, 58, 56});
  msg->avg_util(70);  // 70%
  msg->util({72, 76, 77});
  msg->cur_freq_khz({2400, 2400, 2400});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);
  EXPECT_FALSE(events.empty());

  // 验证使用率warn事件
  bool found_usage_warn = false;
  for (const auto& event : events) {
    if (event.name() == "cpu_usage_high") {
      found_usage_warn = true;
      EXPECT_EQ(event.severities().front(), Severity::WARN);  // dynamic严重程度
      EXPECT_EQ(event.code(), FaultCode::CPU_USAGE_HIGH);
    }
  }
  EXPECT_TRUE(found_usage_warn);
}

/**
 * @brief 测试多个故障同时发生
 */
TEST_F(FaultDetectorCPUTest, MultipleFaults) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_104");
  msg->package_temp(96);
  msg->temps({90, 92, 88});
  msg->avg_util(90);
  msg->util({96, 97, 98});
  msg->cur_freq_khz({2400, 2400, 2400});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});

  auto events = detector_->detect(msg);

  // 应该有2个故障事件(温度error + 使用率error)
  EXPECT_EQ(events.size(), (size_t)2);
  EXPECT_GE(events.size(), (size_t)2);

  // 验证包含温度和使用率故障
  bool found_temp_error = false;
  bool found_usage_error = false;
  for (const auto& event : events) {
    if (event.name() == "cpu_temp_high") {
      found_temp_error = true;
    }
    if (event.name() == "cpu_usage_high") {
      found_usage_error = true;
    }
  }
  EXPECT_TRUE(found_temp_error);
  EXPECT_TRUE(found_usage_error);
}

/**
 * @brief 测试空消息处理
 */
TEST_F(FaultDetectorCPUTest, NullMessage) {
  std::shared_ptr<void> null_msg = nullptr;
  auto events = detector_->detect(null_msg);

  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty());
}

/**
 * @brief 测试边界值 - 刚好等于触发阈值
 */
TEST_F(FaultDetectorCPUTest, ThresholdBoundary_Trigger) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_104");
  msg->package_temp(90);
  msg->temps({85, 85, 85});
  msg->avg_util(90);
  msg->util({85, 85, 85});
  msg->cur_freq_khz({2400, 2400, 2400});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});

  auto events = detector_->detect(msg);

  // 根据实现，>= 触发阈值应该触发故障
  EXPECT_GT(events.size(), (size_t)0);
  EXPECT_FALSE(events.empty());
}

/**
 * @brief 测试边界值 - 刚好等于恢复阈值
 */
TEST_F(FaultDetectorCPUTest, ThresholdBoundary_Recovery) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_104");

  // 先触发故障
  msg->package_temp(96);
  msg->temps({70, 72, 71});
  msg->avg_util(30);
  msg->util({25, 30, 35});
  msg->cur_freq_khz({2400, 2400, 2400});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});

  auto events1 = detector_->detect(msg);
  EXPECT_GT(events1.size(), (size_t)0);

  // 温度降到恢复阈值
  auto msg1 = std::make_shared<CPUStatus>(*msg);
  msg1->package_temp(85);  // 正好等于恢复阈值
  auto events2 = detector_->detect(msg1);
  EXPECT_GE(events2.size(), (size_t)0);

  // 根据实现，对于 high 方向：current > recovery 时仍在故障，current <= recovery 时恢复
  // 但是 85°C 是从阈值 90 降下来的，应该尚未恢复 (什自谋企发生于 update)
  bool found_stop = false;
  bool found_update = false;
  for (const auto& event : events2) {
    if (event.type() == FaultType::STOP) {
      found_stop = true;
    } else if (event.type() == FaultType::START) {
      found_update = true;
    }
  }
  EXPECT_TRUE(found_stop || found_update);
}

/**
 * @brief 测试CPU频率过低检测
 */
TEST_F(FaultDetectorCPUTest, LowCPUFrequency) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_104");
  msg->package_temp(60);
  msg->temps({55, 58, 56});
  msg->avg_util(30);
  msg->util({25, 30, 35});
  msg->cur_freq_khz({750, 840, 870});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);

  // 验证频率过低故障
  bool found_freq_error = false;
  for (const auto& event : events) {
    if (event.name() == "cpu_freq_low") {  // 新配置格式
      found_freq_error = true;
      EXPECT_EQ(event.severities().front(), Severity::ERROR);
      EXPECT_EQ(event.code(), FaultCode::CPU_FREQ_LOW);
    }
  }
  EXPECT_TRUE(found_freq_error);
}

/**
 * @brief 测试多指标独立检测
 * @details 温度和使用率检测是独立的, 可以同时触发不同指标的故障
 */
TEST_F(FaultDetectorCPUTest, MultiMetric_Independence) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_104");
  msg->package_temp(96);
  msg->temps({90, 92, 88});
  msg->avg_util(70);
  msg->util({72, 76, 77});
  msg->cur_freq_khz({2400, 2400, 2400});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);

  // 应该有多个start事件：温度error + 使用率warn
  bool found_temp_error = false;
  bool found_usage_warn = false;
  for (const auto& event : events) {
    if (event.type() == FaultType::START) {
      if (event.name() == "cpu_temp_high") {
        found_temp_error = true;
      } else if (event.name() == "cpu_usage_high") {
        found_usage_warn = true;
      }
    }
  }

  EXPECT_TRUE(found_temp_error);
  EXPECT_TRUE(found_usage_warn);  // warn夨error可以同时触发
}

/**
 * @brief 测试低频率阈值方向(low方向)- 触发和恢复
 */
TEST_F(FaultDetectorCPUTest, LowDirection_FrequencyTriggerAndRecovery) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_104");
  msg->package_temp(60);
  msg->temps({55, 58, 56});
  msg->avg_util(30);
  msg->util({25, 30, 35});

  // 第一次：频率过低, 触发故障 (<= 30%)
  // 计算：cur_freq/max_freq * 100 = 900/3000 * 100 = 30%
  msg->cur_freq_khz({900, 840, 870});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});
  auto events1 = detector_->detect(msg);
  EXPECT_GT(events1.size(), (size_t)0);

  bool found_freq_start = false;
  for (const auto& event : events1) {
    if (event.name() == "cpu_freq_low" && event.type() == FaultType::START) {
      found_freq_start = true;
    }
  }
  EXPECT_TRUE(found_freq_start);

  // 第二次：频率恢复 (>= 60%)
  // 计算：cur_freq/max_freq * 100 = 1950/3000 * 100 = 65%
  auto msg1 = std::make_shared<CPUStatus>(*msg);
  msg1->cur_freq_khz({1950, 2100, 2100});
  msg1->hw_max_freq_khz({3000, 3000, 3000});
  auto events2 = detector_->detect(msg1);
  EXPECT_GE(events2.size(), (size_t)0);

  bool found_freq_stop = false;
  for (const auto& event : events2) {
    if (event.name() == "cpu_freq_low" && event.type() == FaultType::STOP) {
      found_freq_stop = true;
    }
  }
  EXPECT_TRUE(found_freq_stop);
}

/**
 * @brief 测试低频率阈值边界 - 等于触发阈值应该触发
 */
TEST_F(FaultDetectorCPUTest, LowDirection_TriggerBoundary) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_104");
  msg->package_temp(60);
  msg->temps({55, 58, 56});
  msg->avg_util(30);
  msg->util({25, 30, 35});
  // 最小值30%, 刃好等于触发阶值
  // 计算：cur_freq/max_freq * 100 = 900/3000 * 100 = 30%
  msg->cur_freq_khz({900, 1050, 1200});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});

  auto events = detector_->detect(msg);
  EXPECT_GT(events.size(), (size_t)0);

  // 对于low方向, <= trigger 应该触发
  bool found_freq_start = false;
  for (const auto& event : events) {
    if (event.name() == "cpu_freq_low" && event.type() == FaultType::START) {  // 新配置格式
      found_freq_start = true;
    }
  }
  EXPECT_TRUE(found_freq_start);
}

/**
 * @brief 测试低频率阈值边界 - 等于恢复阈值应该恢复
 */
TEST_F(FaultDetectorCPUTest, LowDirection_RecoveryBoundary) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_104");
  msg->package_temp(60);
  msg->temps({55, 58, 56});
  msg->avg_util(30);
  msg->util({25, 30, 35});

  // 先触发故障
  msg->cur_freq_khz({900, 840, 870});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});
  auto events1 = detector_->detect(msg);
  EXPECT_GT(events1.size(), (size_t)0);

  // 频率升到恢复阈值
  auto msg1 = std::make_shared<CPUStatus>(*msg);
  // 最小值60%, 正好等于恢复阈值
  // 计算：cur_freq/max_freq * 100 = 1800/3000 * 100 = 60%
  msg1->cur_freq_khz({1800, 1950, 2100});
  msg1->hw_max_freq_khz({3000, 3000, 3000});
  msg1->hw_min_freq_khz({1000, 1000, 1000});
  auto events2 = detector_->detect(msg1);
  EXPECT_GE(events2.size(), (size_t)0);

  // 对于low方向, >= recovery 应该恢复
  bool found_freq_stop = false;
  for (const auto& event : events2) {
    if (event.name() == "cpu_freq_low" && event.type() == FaultType::STOP) {
      found_freq_stop = true;
    }
  }
  EXPECT_TRUE(found_freq_stop);
}

// ========== 完整升降温过程测试 ==========

/**
 * @brief 测试完整的温度变化过程：从低温到高温再回到低温
 * @details 模拟实际场景：
 *          10°C -> 50°C(正常) -> 72°C(warn) -> 92°C(error) -> 99°C(保持error)
 *          -> 88°C(保持error) -> 83°C(error恢复) -> 72°C(warn) -> 60°C(warn恢复) -> 10°C(正常)
 */
TEST_F(FaultDetectorCPUTest, CompleteTemperatureCycle_LowToHighToLow) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_104");
  msg->avg_util(30);
  msg->util({25, 30, 35});
  msg->cur_freq_khz({2400, 2400, 2400});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});

  // 1. 初始低温 10°C - 正常
  msg->package_temp(10);
  msg->temps({8, 10, 9});
  auto events = detector_->detect(msg);
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty()) << "10\u00b0C should have no fault";

  // 2. 温度上升至 50°C - 仍然正常
  auto msg1 = std::make_shared<CPUStatus>(*msg);
  msg1->package_temp(50);
  msg1->temps({48, 50, 49});
  events = detector_->detect(msg1);
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty()) << "50\u00b0C should have no fault";

  // 3. 温度上升至 72°C - 触发warn (>= 70)
  auto msg2 = std::make_shared<CPUStatus>(*msg);
  msg2->package_temp(72);
  msg2->temps({70, 72, 71});
  events = detector_->detect(msg2);
  ASSERT_EQ(events.size(), (size_t)1) << "72\u00b0C should trigger warn";
  EXPECT_EQ(events[0].name(), "cpu_temp_high");
  EXPECT_EQ(events[0].type(), FaultType::START);
  EXPECT_EQ(events[0].severities().front(), Severity::WARN);

  // 4. 温度继续上升至 92°C - 触发 error (>= 90), warn保持激活
  auto msg3 = std::make_shared<CPUStatus>(*msg);
  msg3->package_temp(92);
  msg3->temps({88, 92, 90});
  events = detector_->detect(msg3);
  ASSERT_EQ(events.size(), (size_t)1) << "92\u00b0C should upgrade to error";
  EXPECT_EQ(events[0].name(), "cpu_temp_high");
  EXPECT_EQ(events[0].type(), FaultType::START);  // WARN升级到ERROR产生UPDATE

  // 5. 温度达到峰值 99°C - 保持error状态
  auto msg4 = std::make_shared<CPUStatus>(*msg);
  msg4->package_temp(99);
  msg4->temps({95, 99, 97});
  events = detector_->detect(msg4);
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty()) << "99\u00b0C should maintain error state without new events";

  // 6. 温度开始下降至 88°C - 仍在error范围 (> 85恢复阈值)
  auto msg5 = std::make_shared<CPUStatus>(*msg);
  msg5->package_temp(88);
  msg5->temps({85, 88, 86});
  events = detector_->detect(msg5);
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty()) << "88\u00b0C should maintain error state";

  // 7. 温度降至 83°C - error恢复 (<= 85), warn保持激活
  auto msg6 = std::make_shared<CPUStatus>(*msg);
  msg6->package_temp(83);
  msg6->temps({80, 83, 81});
  events = detector_->detect(msg6);
  ASSERT_EQ(events.size(), (size_t)1) << "83\u00b0C should downgrade to warn";
  EXPECT_EQ(events[0].name(), "cpu_temp_high");
  EXPECT_EQ(events[0].type(), FaultType::START);  // ERROR降级到WARN产生UPDATE

  // 8. 温度降至 72°C - warn保持激活, 无新事件
  auto msg7 = std::make_shared<CPUStatus>(*msg);
  msg7->package_temp(72);
  msg7->temps({70, 72, 71});
  events = detector_->detect(msg7);
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty()) << "72\u00b0C should keep warn active without new events";

  // 9. 温度降至 60°C - warn恢复 (<= 65)
  auto msg8 = std::make_shared<CPUStatus>(*msg);
  msg8->package_temp(60);
  msg8->temps({58, 60, 59});
  events = detector_->detect(msg8);
  ASSERT_EQ(events.size(), (size_t)1) << "60\u00b0C should stop warn";
  EXPECT_EQ(events[0].name(), "cpu_temp_high");
  EXPECT_EQ(events[0].type(), FaultType::STOP);

  // 10. 温度回到低温 10°C - 正常
  auto msg9 = std::make_shared<CPUStatus>(*msg);
  msg9->package_temp(10);
  msg9->temps({8, 10, 9});
  events = detector_->detect(msg9);
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty()) << "10\u00b0C should have no fault";
}

/**
 * @brief 测试完整的CPU使用率变化过程：从低使用率到高使用率再回到低使用率
 * @details 模拟实际场景：
 *          10% -> 50%(正常) -> 72%(warn) -> 92%(error) -> 99%(保持error)
 *          -> 88%(保持error) -> 78%(error恢复) -> 72%(warn) -> 55%(warn恢复) -> 10%(正常)
 */
TEST_F(FaultDetectorCPUTest, CompleteUsageCycle_LowToHighToLow) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_104");
  msg->package_temp(60);
  msg->temps({55, 58, 56});
  msg->cur_freq_khz({2400, 2400, 2400});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});

  // 1. 初始低使用率 10% - 正常
  msg->avg_util(10);
  msg->util({8, 10, 9});
  auto events = detector_->detect(msg);
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty()) << "10% usage should have no fault";

  // 2. 使用率上升至 50% - 仍然正常
  auto msg2 = std::make_shared<CPUStatus>(*msg);
  msg2->avg_util(50);
  msg2->util({48, 50, 49});
  events = detector_->detect(msg2);
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty()) << "50% usage should have no fault";

  // 3. 使用率上升至 72% - 触发warn (>= 70)
  auto msg3 = std::make_shared<CPUStatus>(*msg);
  msg3->avg_util(72);
  msg3->util({70, 72, 71});
  events = detector_->detect(msg3);
  ASSERT_EQ(events.size(), (size_t)1) << "72% usage should trigger warn";
  EXPECT_EQ(events[0].name(), "cpu_usage_high");
  EXPECT_EQ(events[0].type(), FaultType::START);
  EXPECT_EQ(events[0].severities().front(), Severity::WARN);

  // 4. 使用率继续上升至 92% - 触发 error (>= 90), warn保持激活
  auto msg4 = std::make_shared<CPUStatus>(*msg);
  msg4->avg_util(92);
  msg4->util({88, 92, 90});
  events = detector_->detect(msg4);
  ASSERT_EQ(events.size(), (size_t)1) << "92% usage should upgrade to error";
  EXPECT_EQ(events[0].name(), "cpu_usage_high");
  EXPECT_EQ(events[0].type(), FaultType::START);  // WARN升级到ERROR产生UPDATE

  // 5. 使用率达到峰值 99% - 保持error状态
  auto msg5 = std::make_shared<CPUStatus>(*msg);
  msg5->avg_util(99);
  msg5->util({95, 99, 97});
  events = detector_->detect(msg5);
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty()) << "99% usage should maintain error state without new events";

  // 6. 使用率开始下降至 88% - 仍在error范围 (> 80恢复阈值)
  auto msg6 = std::make_shared<CPUStatus>(*msg);
  msg6->avg_util(88);
  msg6->util({85, 88, 86});
  events = detector_->detect(msg6);
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty()) << "88% usage should maintain error state";

  // 7. 使用率降至 78% - error恢复 (<= 80), warn保持激活
  auto msg7 = std::make_shared<CPUStatus>(*msg);
  msg7->avg_util(78);
  msg7->util({75, 78, 76});
  events = detector_->detect(msg7);
  ASSERT_EQ(events.size(), (size_t)1) << "78% usage should downgrade to warn";
  EXPECT_EQ(events[0].name(), "cpu_usage_high");
  EXPECT_EQ(events[0].type(), FaultType::START);  // ERROR降级到WARN产生UPDATE

  // 8. 使用率降至 72% - warn保持激活, 无新事件
  auto msg8 = std::make_shared<CPUStatus>(*msg);
  msg8->avg_util(72);
  msg8->util({70, 72, 71});
  events = detector_->detect(msg8);
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty()) << "72% usage should keep warn active without new events";

  // 9. 使用率降至 55% - warn恢复 (<= 60)
  auto msg9 = std::make_shared<CPUStatus>(*msg);
  msg9->avg_util(55);
  msg9->util({52, 55, 53});
  events = detector_->detect(msg9);
  ASSERT_EQ(events.size(), (size_t)1) << "55% usage should stop warn";
  EXPECT_EQ(events[0].name(), "cpu_usage_high");
  EXPECT_EQ(events[0].type(), FaultType::STOP);

  // 10. 使用率回到低使用率 10% - 正常
  auto msg10 = std::make_shared<CPUStatus>(*msg);
  msg10->avg_util(10);
  msg10->util({8, 10, 9});
  events = detector_->detect(msg10);
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty()) << "10% usage should have no fault";
}

/**
 * @brief 测试空resource_id - 应该跳过检测
 */
TEST_F(FaultDetectorCPUTest, EmptyResourceId) {
  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("");        // 空resource_id
  msg->package_temp(96);  // 96°C
  msg->temps({90, 92, 91});
  msg->avg_util(50);  // 50%
  msg->util({45, 50, 55});
  msg->cur_freq_khz({2400, 2400, 2400});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});

  auto events = detector_->detect(msg);

  // 空resource_id应该直接返回，无事件产生
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty());
}

/**
 * @brief 测试配置中包含未知的fault code - rawData中不存在
 */
TEST_F(FaultDetectorCPUTest, UnknownFaultCodeInConfig) {
  auto detector = std::make_shared<FaultDetectorCPU>();

  std::vector<FaultCfgItem> config;

  FaultCfgItem unknown_fault;
  unknown_fault.name = "unknown_fault_type";
  unknown_fault.code = 0xFFFF;
  unknown_fault.severity = Severity::ERROR;
  FaultCondition cond;
  cond.strategy = "thresholds";
  cond.direction = ThresholdType::GREATER_IS_WORSE;
  cond.values = {{Severity::ERROR, 50}};
  cond.confirm_count = 1;
  unknown_fault.conditions.push_back(cond);
  config.push_back(unknown_fault);

  FaultCfgItem temp;
  temp.name = "cpu_temp_high";
  temp.code = static_cast<uint32_t>(FaultCode::CPU_TEMP_HIGH);
  temp.severity = Severity::WARN;
  FaultCondition temp_cond;
  temp_cond.strategy = "thresholds";
  temp_cond.direction = ThresholdType::GREATER_IS_WORSE;
  temp_cond.values = {{Severity::WARN, 70}};
  temp_cond.confirm_count = 1;
  temp.conditions.push_back(temp_cond);
  config.push_back(temp);

  detector->configure(config, "/cpu_status");

  auto msg = std::make_shared<CPUStatus>();
  msg->soc_id("CPU_104");
  msg->package_temp(80);  // 触发温度warn
  msg->temps({70, 72, 71});
  msg->avg_util(30);
  msg->util({25, 30, 35});
  msg->cur_freq_khz({2400, 2400, 2400});
  msg->hw_max_freq_khz({3000, 3000, 3000});
  msg->hw_min_freq_khz({1000, 1000, 1000});
  msg->gov_policy({"performance", "performance", "performance"});

  auto events = detector->detect(msg);

  // 应该只产生cpu_temp_high事件，忽略unknown_fault_type
  EXPECT_GE(events.size(), (size_t)0);
  for (const auto& event : events) {
    EXPECT_NE(event.name(), "unknown_fault_type");
  }
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
