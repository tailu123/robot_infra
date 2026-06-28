/**
 * @file test_fault_detector_network.cpp
 * @brief 网络故障检测器单元测试
 */

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "dem/common.hpp"
#include "detector/fault_detector_network.hpp"

using namespace drdds;

using FaultEvent = drdds::msg::FaultEvent;
using NetworkStatus = drdds::msg::NetworkStatus;

class FaultDetectorNetworkTest : public ::testing::Test {
 protected:
  void SetUp() override {
    detector_ = std::make_shared<FaultDetectorNetwork>();

    std::vector<FaultCfgItem> config;

    // network_tx_high: 发送速度过高
    {
      FaultCfgItem item;
      item.name = "network_tx_high";
      item.code = static_cast<uint32_t>(FaultCode::NET_TX_HIGH);
      item.severity = Severity::ERROR;
      FaultCondition cond;
      cond.strategy = "thresholds";
      cond.direction = ThresholdType::GREATER_IS_WORSE;
      cond.values = {{Severity::ERROR, 1}};  // 1 MB/s
      cond.hysteresis = 1.0;                 // 1 MB/s
      cond.confirm_count = 1;
      item.conditions.push_back(cond);
      config.push_back(item);
    }

    // network_rx_high: 接收速度过高
    {
      FaultCfgItem item;
      item.name = "network_rx_high";
      item.code = static_cast<uint32_t>(FaultCode::NET_RX_HIGH);
      item.severity = Severity::ERROR;
      FaultCondition cond;
      cond.strategy = "thresholds";
      cond.direction = ThresholdType::GREATER_IS_WORSE;
      cond.values = {{Severity::ERROR, 1}};  // 1 MB/s
      cond.hysteresis = 1.0;                 // 1 MB/s
      cond.confirm_count = 1;
      item.conditions.push_back(cond);
      config.push_back(item);
    }

    // network_link_down: 链路中断检测
    {
      FaultCfgItem item;
      item.name = "network_link_down";
      item.code = static_cast<uint32_t>(FaultCode::NET_LINK_DOWN);
      item.severity = Severity::ERROR;
      FaultCondition cond;
      cond.strategy = "immediate";
      item.conditions.push_back(cond);
      config.push_back(item);
    }

    // 配置检测器
    detector_->configure(config, "/network_status");
  }

  void TearDown() override { detector_.reset(); }

  std::shared_ptr<FaultDetectorNetwork> detector_;
};

/**
 * @brief 测试检测器初始化
 */
TEST_F(FaultDetectorNetworkTest, Initialization) { ASSERT_NE(detector_, nullptr); }

/**
 * @brief 测试正常网络状态 - 无故障
 */
TEST_F(FaultDetectorNetworkTest, NormalStatus_NoFault) {
  auto msg = std::make_shared<NetworkStatus>();
  msg->soc_id("CPU_103");
  msg->iface("eth0");
  msg->is_up(true);
  msg->tx_bytes_per_sec(512 * 1024);  // 0.5 MB/s, 低于触发阈值
  msg->rx_bytes_per_sec(512 * 1024);  // 0.5 MB/s

  auto events = detector_->detect(msg);

  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty());
}

/**
 * @brief 测试TX速度过高 - error级别
 */
TEST_F(FaultDetectorNetworkTest, HighTxSpeed_Error) {
  auto msg = std::make_shared<NetworkStatus>();
  msg->soc_id("CPU_103");
  msg->iface("eth0");
  msg->is_up(true);
  msg->tx_bytes_per_sec(2 * 1024 * 1024);  // 2 MB/s, 高于1MB/s触发阈值
  msg->rx_bytes_per_sec(512 * 1024);       // 0.5 MB/s

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);
  EXPECT_FALSE(events.empty());

  bool found_tx_error = false;
  for (const auto& event : events) {
    if (event.name() == "network_tx_high") {
      found_tx_error = true;
      EXPECT_EQ(event.type(), FaultType::START);
      EXPECT_EQ(event.severities().front(), Severity::ERROR);
      EXPECT_EQ(event.code(), FaultCode::NET_TX_HIGH);
      EXPECT_EQ(event.resources(), (std::vector<std::string>{"CPU_103:eth0"}));
    }
  }
  EXPECT_TRUE(found_tx_error);
}

/**
 * @brief 测试RX速度过高 - error级别
 */
TEST_F(FaultDetectorNetworkTest, HighRxSpeed_Error) {
  auto msg = std::make_shared<NetworkStatus>();
  msg->soc_id("CPU_103");
  msg->iface("eth0");
  msg->is_up(true);
  msg->tx_bytes_per_sec(512 * 1024);       // 0.5 MB/s
  msg->rx_bytes_per_sec(2 * 1024 * 1024);  // 2 MB/s

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);

  bool found_rx_error = false;
  for (const auto& event : events) {
    if (event.name() == "network_rx_high") {
      found_rx_error = true;
      EXPECT_EQ(event.severities().front(), Severity::ERROR);
      EXPECT_EQ(event.code(), FaultCode::NET_RX_HIGH);
    }
  }
  EXPECT_TRUE(found_rx_error);
}

/**
 * @brief 测试故障恢复
 */
TEST_F(FaultDetectorNetworkTest, FaultRecovery) {
  auto msg = std::make_shared<NetworkStatus>();
  msg->soc_id("CPU_103");
  msg->iface("eth0");
  msg->is_up(true);

  // 第一次检测：TX速度过高, 产生故障
  msg->tx_bytes_per_sec(2 * 1024 * 1024);  // 2 MB/s
  msg->rx_bytes_per_sec(512 * 1024);       // 0.5 MB/s

  auto events1 = detector_->detect(msg);
  EXPECT_GT(events1.size(), (size_t)0);

  // 第二次检测：TX速度恢复正常
  auto msg1 = std::make_shared<NetworkStatus>(*msg);
  msg1->tx_bytes_per_sec(300 * 1024);  // 0.3 MB/s
  auto events2 = detector_->detect(msg1);

  bool found_stop_event = false;
  for (const auto& event : events2) {
    if (event.type() == FaultType::STOP && event.name() == "network_tx_high") {
      found_stop_event = true;
    }
  }
  EXPECT_TRUE(found_stop_event);
}

/**
 * @brief 测试多个故障同时发生
 */
TEST_F(FaultDetectorNetworkTest, MultipleFaults) {
  auto msg = std::make_shared<NetworkStatus>();
  msg->soc_id("CPU_103");
  msg->iface("eth0");
  msg->is_up(true);
  msg->tx_bytes_per_sec(2 * 1024 * 1024);  // 2 MB/s
  msg->rx_bytes_per_sec(2 * 1024 * 1024);  // 2 MB/s

  auto events = detector_->detect(msg);

  EXPECT_GE(events.size(), (size_t)2);

  bool found_tx_error = false;
  bool found_rx_error = false;
  for (const auto& event : events) {
    if (event.name() == "network_tx_high") {
      found_tx_error = true;
    }
    if (event.name() == "network_rx_high") {
      found_rx_error = true;
    }
  }
  EXPECT_TRUE(found_tx_error);
  EXPECT_TRUE(found_rx_error);
}

/**
 * @brief 测试空消息处理
 */
TEST_F(FaultDetectorNetworkTest, NullMessage) {
  std::shared_ptr<void> null_msg = nullptr;
  auto events = detector_->detect(null_msg);

  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty());
}

/**
 * @brief 测试完整的TX速度变化过程
 */
TEST_F(FaultDetectorNetworkTest, CompleteTxSpeedCycle) {
  auto msg = std::make_shared<NetworkStatus>();
  msg->soc_id("CPU_103");
  msg->iface("eth0");
  msg->is_up(true);
  msg->rx_bytes_per_sec(512 * 1024);  // 0.5 MB/s

  // 1. 初始低速 - 正常
  msg->tx_bytes_per_sec(512 * 1024);  // 0.5 MB/s
  auto events = detector_->detect(msg);
  EXPECT_EQ(events.size(), (size_t)0);

  // 2. 速度升至 2 MB/s - 触发error
  auto msg2 = std::make_shared<NetworkStatus>(*msg);
  msg2->tx_bytes_per_sec(2 * 1024 * 1024);  // 2 MB/s
  events = detector_->detect(msg2);
  ASSERT_EQ(events.size(), (size_t)1);
  EXPECT_EQ(events[0].name(), "network_tx_high");
  EXPECT_EQ(events[0].type(), FaultType::START);

  // 3. 速度降至 0.3 MB/s - error恢复
  auto msg3 = std::make_shared<NetworkStatus>(*msg);
  msg3->tx_bytes_per_sec(300 * 1024);  // 0.3 MB/s
  events = detector_->detect(msg3);
  ASSERT_EQ(events.size(), (size_t)1);
  EXPECT_EQ(events[0].name(), "network_tx_high");
  EXPECT_EQ(events[0].type(), FaultType::STOP);
}

/**
 * @brief 测试链路中断 - error级别
 */
TEST_F(FaultDetectorNetworkTest, LinkDown_Error) {
  auto msg = std::make_shared<NetworkStatus>();
  msg->soc_id("CPU_103");
  msg->iface("eth0");
  msg->is_up(false);  // 链路中断
  msg->tx_bytes_per_sec(0);
  msg->rx_bytes_per_sec(0);

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);

  bool found_link_down = false;
  for (const auto& event : events) {
    if (event.name() == "network_link_down") {
      found_link_down = true;
      EXPECT_EQ(event.severities().front(), Severity::ERROR);
      EXPECT_EQ(event.code(), FaultCode::NET_LINK_DOWN);
      EXPECT_EQ(event.type(), FaultType::START);
    }
  }
  EXPECT_TRUE(found_link_down);

  // 测试链路恢复
  auto msg_up = std::make_shared<NetworkStatus>(*msg);
  msg_up->is_up(true);
  auto events_up = detector_->detect(msg_up);

  bool found_link_recovery = false;
  for (const auto& event : events_up) {
    if (event.name() == "network_link_down" && event.type() == FaultType::STOP) {
      found_link_recovery = true;
    }
  }
  EXPECT_TRUE(found_link_recovery);
}

/**
 * @brief 测试链路状态重复检测 - 不产生重复事件
 */
TEST_F(FaultDetectorNetworkTest, LinkDown_RepeatState_NoEvent) {
  auto msg = std::make_shared<NetworkStatus>();
  msg->soc_id("CPU_103");
  msg->iface("eth0");
  msg->is_up(false);  // 故障状态
  msg->tx_bytes_per_sec(0);
  msg->rx_bytes_per_sec(0);

  // 第1次：故障状态 → START事件
  auto events1 = detector_->detect(msg);
  ASSERT_EQ(events1.size(), (size_t)1);
  EXPECT_EQ(events1[0].name(), "network_link_down");
  EXPECT_EQ(events1[0].type(), FaultType::START);

  // 第2次：仍为故障状态 → 无新事件（状态未变化）
  auto events2 = detector_->detect(msg);
  EXPECT_EQ(events2.size(), (size_t)0);  // ← 关键：相同状态不产生事件

  // 第3次：恢复正常 → STOP事件
  auto msg_up = std::make_shared<NetworkStatus>(*msg);
  msg_up->is_up(true);
  auto events3 = detector_->detect(msg_up);
  ASSERT_EQ(events3.size(), (size_t)1);
  EXPECT_EQ(events3[0].type(), FaultType::STOP);
}

/**
 * @brief 测试链路中断的exclude排除逻辑 - wlan0应被排除
 */
TEST_F(FaultDetectorNetworkTest, ExcludeLogic_LinkDownExcluded) {
  // 重新配置检测器，仅添加 NET_LINK_DOWN 并排除 wlan0
  std::vector<FaultCfgItem> config;

  FaultCfgItem link_cfg;
  link_cfg.name = "network_link_down";
  link_cfg.code = static_cast<uint32_t>(FaultCode::NET_LINK_DOWN);
  link_cfg.severity = Severity::ERROR;
  FaultCondition cond;
  cond.strategy = "immediate";
  cond.except = {"wlan0"};
  link_cfg.conditions.push_back(cond);
  config.push_back(link_cfg);

  detector_->configure(config, "/network_status");

  // 测试1: eth0接口链路中断应触发故障（不在 except 列表中）
  auto msg_eth0 = std::make_shared<NetworkStatus>();
  msg_eth0->soc_id("CPU_103");
  msg_eth0->iface("eth0");
  msg_eth0->is_up(false);
  msg_eth0->tx_bytes_per_sec(0);
  msg_eth0->rx_bytes_per_sec(0);

  auto events_eth0 = detector_->detect(msg_eth0);

  bool found_eth0_fault = false;
  for (const auto& event : events_eth0) {
    if (event.name() == "network_link_down") {
      found_eth0_fault = true;
      EXPECT_EQ(event.type(), FaultType::START);
    }
  }
  EXPECT_TRUE(found_eth0_fault) << "eth0 should trigger link_down fault";

  // 测试2: wlan0接口链路中断不应触发故障（在 except 列表中）
  auto msg_wlan0 = std::make_shared<NetworkStatus>();
  msg_wlan0->soc_id("CPU_103");
  msg_wlan0->iface("wlan0");
  msg_wlan0->is_up(false);
  msg_wlan0->tx_bytes_per_sec(0);
  msg_wlan0->rx_bytes_per_sec(0);

  auto events_wlan0 = detector_->detect(msg_wlan0);

  bool found_wlan0_fault = false;
  for (const auto& event : events_wlan0) {
    if (event.name() == "network_link_down") {
      found_wlan0_fault = true;
    }
  }
  EXPECT_FALSE(found_wlan0_fault) << "wlan0 should be excluded from link_down detection";
}

/**
 * @brief 测试空resource_id - 应该跳过检测
 */
TEST_F(FaultDetectorNetworkTest, EmptyResourceId) {
  auto msg = std::make_shared<NetworkStatus>();
  msg->soc_id("");  // 空soc_id
  msg->iface("eth0");
  msg->is_up(true);
  msg->tx_bytes_per_sec(2 * 1024 * 1024);  // 2 MB/s
  msg->rx_bytes_per_sec(2 * 1024 * 1024);

  auto events = detector_->detect(msg);

  // 空soc_id应该直接返回，无事件产生
  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty());
}

/**
 * @brief 测试exclude排除逻辑 - wlan0接口应被排除在检测之外
 */
TEST_F(FaultDetectorNetworkTest, ExcludeLogic_InterfaceExcluded) {
  // 重新配置检测器，在 NET_TX_HIGH 上添加 except 排除 wlan0
  std::vector<FaultCfgItem> config;

  FaultCfgItem tx_cfg;
  tx_cfg.name = "network_tx_high";
  tx_cfg.code = static_cast<uint32_t>(FaultCode::NET_TX_HIGH);
  tx_cfg.severity = Severity::ERROR;
  FaultCondition cond;
  cond.strategy = "thresholds";
  cond.direction = ThresholdType::GREATER_IS_WORSE;
  cond.values = {{Severity::ERROR, 1}};
  cond.hysteresis = 1.0;
  cond.confirm_count = 1;
  cond.except = {"wlan0"};
  tx_cfg.conditions.push_back(cond);
  config.push_back(tx_cfg);

  detector_->configure(config, "/network_status");

  // 测试1: eth0接口应触发故障（不在 except 列表中）
  auto msg_eth0 = std::make_shared<NetworkStatus>();
  msg_eth0->soc_id("CPU_103");
  msg_eth0->iface("eth0");
  msg_eth0->is_up(true);
  msg_eth0->tx_bytes_per_sec(2 * 1024 * 1024);  // 高于1MB/s
  msg_eth0->rx_bytes_per_sec(0);

  auto events_eth0 = detector_->detect(msg_eth0);

  bool found_eth0_fault = false;
  for (const auto& event : events_eth0) {
    if (event.name() == "network_tx_high") {
      found_eth0_fault = true;
      EXPECT_EQ(event.type(), FaultType::START);
    }
  }
  EXPECT_TRUE(found_eth0_fault) << "eth0 should trigger tx_high fault";

  // 测试2: wlan0接口不应触发故障（在 except 列表中）
  auto msg_wlan0 = std::make_shared<NetworkStatus>();
  msg_wlan0->soc_id("CPU_103");
  msg_wlan0->iface("wlan0");
  msg_wlan0->is_up(true);
  msg_wlan0->tx_bytes_per_sec(2 * 1024 * 1024);  // 高于1MB/s
  msg_wlan0->rx_bytes_per_sec(0);

  auto events_wlan0 = detector_->detect(msg_wlan0);

  bool found_wlan0_fault = false;
  for (const auto& event : events_wlan0) {
    if (event.name() == "network_tx_high") {
      found_wlan0_fault = true;
    }
  }
  EXPECT_FALSE(found_wlan0_fault) << "wlan0 should be excluded from tx_high detection";
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
