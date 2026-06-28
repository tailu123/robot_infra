/**
 * @file test_fault_detector_memory.cpp
 * @brief 内存故障检测器单元测试
 */

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "dem/common.hpp"
#include "detector/fault_detector_memory.hpp"

using namespace drdds;

using FaultEvent = drdds::msg::FaultEvent;
using MemoryStatus = drdds::msg::MemoryStatus;

class FaultDetectorMemoryTest : public ::testing::Test {
 protected:
  void SetUp() override {
    detector_ = std::make_shared<FaultDetectorMemory>();

    std::vector<FaultCfgItem> config;

    FaultCfgItem util_high;
    util_high.name = "memory_available_low";
    util_high.code = static_cast<uint32_t>(FaultCode::MEM_AVAILABLE_LOW);
    util_high.severity = Severity::WARN;

    FaultCondition cond;
    cond.strategy = "thresholds";
    cond.direction = ThresholdType::LESS_IS_WORSE;
    cond.values = {{Severity::WARN, 102400.0}};
    cond.hysteresis = 51200.0;
    cond.confirm_count = 1;
    util_high.conditions.push_back(cond);

    config.push_back(util_high);

    detector_->configure(config, "/memory_status");
  }

  void TearDown() override { detector_.reset(); }

  std::shared_ptr<FaultDetectorMemory> detector_;
};

/**
 * @brief 测试检测器初始化
 */
TEST_F(FaultDetectorMemoryTest, Initialization) { ASSERT_NE(detector_, nullptr); }

/**
 * @brief 测试正常内存状态 - 无故障
 */
TEST_F(FaultDetectorMemoryTest, NormalStatus_NoFault) {
  auto msg = std::make_shared<MemoryStatus>();
  msg->soc_id("CPU_103");
  msg->mem_available_kb(200000);  // 200MB 可用, 高于触发阈值, 正常

  auto events = detector_->detect(msg);

  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty());
}

/**
 * @brief 测试内存使用率过高 - warn级别
 */
TEST_F(FaultDetectorMemoryTest, HighMemoryUtil_Warn) {
  auto msg = std::make_shared<MemoryStatus>();
  msg->soc_id("CPU_103");
  msg->mem_available_kb(50000);  // 50MB 可用, 低于102400KB触发阈值, 应触发告警
  msg->mem_buffers_kb(10000);
  msg->mem_cached_kb(50000);
  msg->swap_total_kb(204800);
  msg->swap_free_kb(204800);

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);
  EXPECT_FALSE(events.empty());

  bool found_util_warn = false;
  for (const auto& event : events) {
    if (event.name() == "memory_available_low") {
      found_util_warn = true;
      EXPECT_EQ(event.type(), FaultType::START);
      EXPECT_EQ(event.severities().front(), Severity::WARN);
      EXPECT_EQ(event.code(), (uint32_t)FaultCode::MEM_AVAILABLE_LOW);
      EXPECT_EQ(event.resources(), (std::vector<std::string>{"CPU_103"}));
    }
  }
  EXPECT_TRUE(found_util_warn);
}

/**
 * @brief 测试故障恢复
 */
TEST_F(FaultDetectorMemoryTest, FaultRecovery) {
  auto msg = std::make_shared<MemoryStatus>();
  msg->soc_id("CPU_103");
  msg->mem_available_kb(50000);  // 50MB 可用, 触发故障
  msg->mem_buffers_kb(10000);
  msg->mem_cached_kb(50000);
  msg->swap_total_kb(204800);
  msg->swap_free_kb(204800);

  // 第一次检测：可用内存过低, 产生故障
  auto events1 = detector_->detect(msg);
  EXPECT_GT(events1.size(), (size_t)0);
  EXPECT_EQ(events1[0].type(), FaultType::START);

  // 第二次检测：可用内存恢复, 产生恢复事件
  auto msg2 = std::make_shared<MemoryStatus>();
  msg2->soc_id("CPU_103");
  msg2->mem_available_kb(160000);  // 160MB, 高于153600KB恢复阈值
  msg2->mem_buffers_kb(15000);
  msg2->mem_cached_kb(80000);
  msg2->swap_total_kb(204800);
  msg2->swap_free_kb(204800);
  auto events2 = detector_->detect(msg2);
  EXPECT_GE(events2.size(), (size_t)0);

  bool found_stop_event = false;
  for (const auto& event : events2) {
    if (event.type() == FaultType::STOP && event.name() == "memory_available_low") {
      found_stop_event = true;
    }
  }
  EXPECT_TRUE(found_stop_event);
}

/**
 * @brief 测试多个故障同时发生
 */
TEST_F(FaultDetectorMemoryTest, MultipleFaults) {
  auto msg = std::make_shared<MemoryStatus>();
  msg->soc_id("CPU_103");
  msg->mem_available_kb(50000);  // 50MB, 触发使用率警告

  auto events = detector_->detect(msg);

  EXPECT_GE(events.size(), (size_t)1);

  bool found_util_warn = false;
  for (const auto& event : events) {
    if (event.name() == "memory_available_low") {
      found_util_warn = true;
    }
  }
  EXPECT_TRUE(found_util_warn);
}

/**
 * @brief 测试空消息处理
 */
TEST_F(FaultDetectorMemoryTest, NullMessage) {
  std::shared_ptr<void> null_msg = nullptr;
  auto events = detector_->detect(null_msg);

  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty());
}

/**
 * @brief 测试边界值 - 刚好等于触发阈值
 */
TEST_F(FaultDetectorMemoryTest, ThresholdBoundary_Trigger) {
  auto msg = std::make_shared<MemoryStatus>();
  msg->soc_id("CPU_103");
  msg->mem_available_kb(102400);  // 刚好等于触发阈值, 应触发告警(low方向：<=触发)

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);
  EXPECT_FALSE(events.empty());
}

/**
 * @brief 测试完整的内存可用量变化过程
 */
TEST_F(FaultDetectorMemoryTest, CompleteUtilCycle) {
  auto msg = std::make_shared<MemoryStatus>();
  msg->soc_id("CPU_103");

  // 1. 初始高可用内存 - 正常
  msg->mem_available_kb(200000);  // 200MB, 高于102400KB, 正常
  auto events = detector_->detect(msg);
  EXPECT_EQ(events.size(), (size_t)0);

  // 2. 可用内存降至 80MB - 触发warn
  auto msg2 = std::make_shared<MemoryStatus>(*msg);
  msg2->mem_available_kb(80000);  // 80MB, 低于102400KB触发阈值
  events = detector_->detect(msg2);
  ASSERT_EQ(events.size(), (size_t)1);
  EXPECT_EQ(events[0].name(), "memory_available_low");
  EXPECT_EQ(events[0].type(), FaultType::START);

  // 3. 可用内存继续降至 30MB - warn仍然激活
  auto msg3 = std::make_shared<MemoryStatus>(*msg);
  msg3->mem_available_kb(30000);  // 30MB, 仍低于恢复阈值, 保持告警
  events = detector_->detect(msg3);
  EXPECT_EQ(events.size(), (size_t)0);  // 没有新事件

  // 4. 可用内存升至 160MB - warn恢复
  auto msg4 = std::make_shared<MemoryStatus>(*msg);
  msg4->mem_available_kb(160000);  // 160MB, 高于153600KB恢复阈值
  events = detector_->detect(msg4);
  ASSERT_EQ(events.size(), (size_t)1);
  EXPECT_EQ(events[0].name(), "memory_available_low");
  EXPECT_EQ(events[0].type(), FaultType::STOP);
}

/**
 * @brief 测试空resource_id - 应该跳过检测
 */
TEST_F(FaultDetectorMemoryTest, EmptyResourceId) {
  auto msg = std::make_shared<MemoryStatus>();
  msg->soc_id("");               // 空resource_id
  msg->mem_available_kb(50000);  // 50MB

  auto events = detector_->detect(msg);

  // 空resource_id应该直接返回，无事件产生
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty());
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
