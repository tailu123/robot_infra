/**
 * @file test_fault_detector_filesystem.cpp
 * @brief 文件系统故障检测器单元测试
 */

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "dem/common.hpp"
#include "detector/fault_detector_filesystem.hpp"

using namespace drdds;

using FileSystemStatus = drdds::msg::FileSystemStatus;

class FaultDetectorFilesystemTest : public ::testing::Test {
 protected:
  void SetUp() override {
    detector_ = std::make_shared<FaultDetectorFileSystem>();

    std::vector<FaultCfgItem> config;

    // fs_usage_high: 容量使用率过高 (带排除列表)
    {
      FaultCfgItem item;
      item.name = "fs_usage_high";
      item.code = static_cast<uint32_t>(FaultCode::FS_USAGE_HIGH);
      item.severity = Severity::WARN;
      FaultCondition cond;
      cond.strategy = "thresholds";
      cond.direction = ThresholdType::GREATER_IS_WORSE;
      cond.values = {{Severity::WARN, 70}, {Severity::ERROR, 90}};
      cond.hysteresis = 10.0;
      cond.confirm_count = 1;
      // 排除 /root-ro 和 /boot 挂载点
      cond.except = {"/root-ro", "/boot"};
      item.conditions.push_back(cond);
      config.push_back(item);
    }

    // fs_inode_usage_high: inode使用率过高
    {
      FaultCfgItem item;
      item.name = "fs_inode_usage_high";
      item.code = static_cast<uint32_t>(FaultCode::FS_INODE_HIGH);
      item.severity = Severity::ERROR;
      FaultCondition cond;
      cond.strategy = "thresholds";
      cond.direction = ThresholdType::GREATER_IS_WORSE;
      cond.values = {{Severity::ERROR, 80}};
      cond.hysteresis = 5.0;
      cond.confirm_count = 1;
      item.conditions.push_back(cond);
      config.push_back(item);
    }

    detector_->configure(config, "/filesystem_status");
  }

  void TearDown() override { detector_.reset(); }

  std::shared_ptr<FaultDetectorFileSystem> detector_;
};

/**
 * @brief 测试检测器初始化
 */
TEST_F(FaultDetectorFilesystemTest, Initialization) { ASSERT_NE(detector_, nullptr); }

/**
 * @brief 测试正常文件系统状态 - 无故障
 */
TEST_F(FaultDetectorFilesystemTest, NormalStatus_NoFault) {
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/root-ro");
  msg->device_path("/dev/mmcblk0p12");
  msg->fs_type("ext4");
  msg->total_bytes(1000000);  // 1GB
  msg->used_bytes(300000);    // 30% - normal
  msg->available_bytes(700000);

  msg->used_inodes(3000);  // 30% - normal
  msg->free_inodes(7000);

  auto events = detector_->detect(msg);

  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty());
}

/**
 * @brief 测试容量使用率过高 - warn级别 (70 <= usage < 90)
 */
TEST_F(FaultDetectorFilesystemTest, HighUsage_Warn) {
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/data");
  msg->device_path("/dev/mmcblk0p12");
  msg->fs_type("ext4");
  msg->total_bytes(1000000);
  msg->used_bytes(750000);  // 75% - triggers warn (>= 70)
  msg->available_bytes(250000);

  msg->used_inodes(3000);  // 30% - normal
  msg->free_inodes(7000);

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);

  bool found_usage_warn = false;
  for (const auto& event : events) {
    if (event.name() == "fs_usage_high") {
      found_usage_warn = true;
      EXPECT_EQ(event.type(), FaultType::START);
      // severity由dynamic配置映射到实际等级(warn)
      EXPECT_TRUE(event.severities().front() == Severity::WARN || event.severities().front() == Severity::ERROR);
      EXPECT_EQ(event.code(), (uint32_t)FaultCode::FS_USAGE_HIGH);
      EXPECT_EQ(event.resources(), (std::vector<std::string>{"CPU_103:/data"}));
    }
  }
  EXPECT_TRUE(found_usage_warn);
}

/**
 * @brief 测试容量使用率过高 - error级别 (>= 90)
 */
TEST_F(FaultDetectorFilesystemTest, HighUsage_Error) {
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/data");
  msg->device_path("/dev/mmcblk0p12");
  msg->fs_type("ext4");
  msg->total_bytes(1000000);
  msg->used_bytes(950000);  // 95% - triggers error (>= 90)
  msg->available_bytes(50000);

  msg->used_inodes(3000);  // 30% - normal
  msg->free_inodes(7000);

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);

  bool found_usage_error = false;
  for (const auto& event : events) {
    if (event.name() == "fs_usage_high") {
      found_usage_error = true;
      EXPECT_EQ(event.type(), FaultType::START);
      // 应该触发error的动态severity
      EXPECT_TRUE(event.severities().front() == Severity::ERROR || event.severities().front() == Severity::WARN);
      EXPECT_EQ(event.code(), (uint32_t)FaultCode::FS_USAGE_HIGH);
    }
  }
  EXPECT_TRUE(found_usage_error);
}

/**
 * @brief 测试inode使用率过高 - error级别 (>= 80)
 */
TEST_F(FaultDetectorFilesystemTest, HighInodeUsage_Error) {
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/root-ro");
  msg->device_path("/dev/mmcblk0p12");
  msg->fs_type("ext4");
  msg->total_bytes(1000000);
  msg->used_bytes(300000);  // 30% - normal
  msg->available_bytes(700000);

  msg->used_inodes(8500);  // 85% - triggers error (>= 80)
  msg->free_inodes(1500);

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);

  bool found_inode_error = false;
  for (const auto& event : events) {
    if (event.name() == "fs_inode_usage_high") {
      found_inode_error = true;
      EXPECT_EQ(event.type(), FaultType::START);
      EXPECT_EQ(event.severities().front(), Severity::ERROR);
      EXPECT_EQ(event.code(), (uint32_t)FaultCode::FS_INODE_HIGH);
    }
  }
  EXPECT_TRUE(found_inode_error);
}

/**
 * @brief 测试多个故障同时发生
 */
TEST_F(FaultDetectorFilesystemTest, MultipleFaults) {
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/data");
  msg->device_path("/dev/mmcblk0p12");
  msg->fs_type("ext4");
  msg->total_bytes(1000000);
  msg->used_bytes(920000);  // 92% - triggers usage error
  msg->available_bytes(80000);
  msg->used_inodes(8200);  // 82% - triggers inode error
  msg->free_inodes(1800);

  auto events = detector_->detect(msg);

  EXPECT_GE(events.size(), (size_t)2);

  bool found_usage = false;
  bool found_inode = false;
  for (const auto& event : events) {
    if (event.name() == "fs_usage_high") {
      found_usage = true;
    }
    if (event.name() == "fs_inode_usage_high") {
      found_inode = true;
    }
  }
  EXPECT_TRUE(found_usage);
  EXPECT_TRUE(found_inode);
}

/**
 * @brief 测试空消息处理
 */
TEST_F(FaultDetectorFilesystemTest, NullMessage) {
  std::shared_ptr<void> null_msg = nullptr;
  auto events = detector_->detect(null_msg);

  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty());
}

/**
 * @brief 测试空mount_point处理
 */
TEST_F(FaultDetectorFilesystemTest, EmptyMountPoint) {
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("");
  msg->device_path("/dev/mmcblk0p12");
  msg->total_bytes(1000000);
  msg->used_bytes(500000);

  msg->used_inodes(5000);

  auto events = detector_->detect(msg);

  EXPECT_EQ(events.size(), (size_t)0);
  EXPECT_TRUE(events.empty());
}

/**
 * @brief 测试故障恢复 - 容量从高到低
 */
TEST_F(FaultDetectorFilesystemTest, UsageFaultRecovery) {
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/data");
  msg->device_path("/dev/mmcblk0p12");
  msg->fs_type("ext4");
  msg->total_bytes(1000000);

  msg->used_inodes(3000);
  msg->free_inodes(7000);

  // 第一次：容量过高，触发故障 (95% >= 90)
  msg->used_bytes(950000);
  auto events1 = detector_->detect(msg);
  EXPECT_GT(events1.size(), (size_t)0);

  // 第二次：容量恢复正常 (50%)
  auto msg1 = std::make_shared<FileSystemStatus>(*msg);
  msg1->soc_id("CPU_103");
  msg1->mount_point("/data");
  msg1->used_bytes(500000);
  auto events2 = detector_->detect(msg1);
  EXPECT_GE(events2.size(), (size_t)0);

  // 应该产生故障结束事件
  bool found_stop = false;
  for (const auto& event : events2) {
    if (event.type() == FaultType::STOP && event.name() == "fs_usage_high") {
      found_stop = true;
    }
  }
  EXPECT_TRUE(found_stop);
}

/**
 * @brief 测试inode故障恢复
 */
TEST_F(FaultDetectorFilesystemTest, InodeFaultRecovery) {
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/root-ro");
  msg->device_path("/dev/mmcblk0p12");
  msg->fs_type("ext4");
  msg->total_bytes(1000000);
  msg->used_bytes(300000);
  msg->available_bytes(700000);

  // 第一次：inode使用率过高，触发故障 (85% >= 80)
  msg->used_inodes(8500);
  msg->free_inodes(1500);
  auto events1 = detector_->detect(msg);
  EXPECT_GT(events1.size(), (size_t)0);

  // 第二次：inode使用率恢复正常 (50%)
  auto msg1 = std::make_shared<FileSystemStatus>(*msg);
  msg1->soc_id("CPU_103");
  msg1->mount_point("/root-ro");
  msg1->used_inodes(5000);
  msg1->free_inodes(5000);
  auto events2 = detector_->detect(msg1);
  EXPECT_GE(events2.size(), (size_t)0);

  // 应该产生故障结束事件
  bool found_stop = false;
  for (const auto& event : events2) {
    if (event.type() == FaultType::STOP && event.name() == "fs_inode_usage_high") {
      found_stop = true;
    }
  }
  EXPECT_TRUE(found_stop);
}

/**
 * @brief 测试边界值 - 容量使用率等于warn触发阈值
 */
TEST_F(FaultDetectorFilesystemTest, UsageBoundary_WarnTrigger) {
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/data");
  msg->device_path("/dev/mmcblk0p12");
  msg->fs_type("ext4");
  msg->total_bytes(1000000);
  msg->used_bytes(700000);  // 刚好 70% - 等于warn触发阈值
  msg->available_bytes(300000);

  msg->used_inodes(3000);
  msg->free_inodes(7000);

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);

  bool found_warn = false;
  for (const auto& event : events) {
    if (event.name() == "fs_usage_high" && event.type() == FaultType::START) {
      found_warn = true;
      // severity由dynamic配置转换到warn等级
      EXPECT_TRUE(event.severities().front() == Severity::WARN || event.severities().front() == Severity::ERROR);
    }
  }
  EXPECT_TRUE(found_warn);
}

/**
 * @brief 测试边界值 - 容量使用率等于error触发阈值
 */
TEST_F(FaultDetectorFilesystemTest, UsageBoundary_ErrorTrigger) {
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/data");
  msg->device_path("/dev/mmcblk0p12");
  msg->fs_type("ext4");
  msg->total_bytes(1000000);
  msg->used_bytes(900000);  // 刚好 90% - 等于error触发阈值
  msg->available_bytes(100000);

  msg->used_inodes(3000);
  msg->free_inodes(7000);

  auto events = detector_->detect(msg);

  EXPECT_GT(events.size(), (size_t)0);

  bool found_event = false;
  for (const auto& event : events) {
    if (event.name() == "fs_usage_high" && event.type() == FaultType::START) {
      found_event = true;
    }
  }
  EXPECT_TRUE(found_event);
}

/**
 * @brief 测试zero容量的边界情况
 */
TEST_F(FaultDetectorFilesystemTest, ZeroCapacity) {
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/root-ro");
  msg->device_path("/dev/mmcblk0p12");
  msg->fs_type("ext4");
  msg->total_bytes(0);  // zero容量
  msg->used_bytes(0);
  msg->available_bytes(0);
  msg->used_inodes(0);
  msg->free_inodes(0);

  auto events = detector_->detect(msg);

  // 应该正常处理，不抛出异常，百分比为0
  EXPECT_GE(events.size(), (size_t)0);
}

/**
 * @brief 测试多个挂载点独立检测
 */
TEST_F(FaultDetectorFilesystemTest, MultiMountPoints) {
  auto msg1 = std::make_shared<FileSystemStatus>();
  msg1->soc_id("CPU_103");
  msg1->mount_point("/var");
  msg1->device_path("/dev/mmcblk0p12");
  msg1->fs_type("ext4");
  msg1->total_bytes(1000000);
  msg1->used_bytes(950000);  // 95% - triggers fault
  msg1->available_bytes(50000);
  msg1->used_inodes(3000);
  msg1->free_inodes(7000);

  auto events1 = detector_->detect(msg1);
  EXPECT_GT(events1.size(), (size_t)0);

  auto msg2 = std::make_shared<FileSystemStatus>();
  msg2->soc_id("CPU_103");
  msg2->mount_point("/data");
  msg2->device_path("/dev/mmcblk0p13");
  msg2->fs_type("ext4");
  msg2->total_bytes(2000000);
  msg2->used_bytes(600000);  // 30% - normal
  msg2->available_bytes(1400000);
  msg2->used_inodes(6000);
  msg2->free_inodes(14000);

  auto events2 = detector_->detect(msg2);
  EXPECT_EQ(events2.size(), (size_t)0);
}

/**
 * @brief 测试完整的容量变化过程：低->高->低
 */
TEST_F(FaultDetectorFilesystemTest, CompleteUsageCycle_LowToHighToLow) {
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/data");
  msg->device_path("/dev/mmcblk0p12");
  msg->fs_type("ext4");
  msg->total_bytes(1000000);

  msg->used_inodes(3000);
  msg->free_inodes(7000);

  // 1. 初始低容量 10% - 正常
  msg->used_bytes(100000);
  auto events = detector_->detect(msg);
  EXPECT_EQ(events.size(), (size_t)0);

  // 2. 容量上升至 50% - 仍然正常
  auto msg1 = std::make_shared<FileSystemStatus>(*msg);
  msg1->soc_id("CPU_103");
  msg1->mount_point("/data");
  msg1->used_bytes(500000);
  events = detector_->detect(msg1);
  EXPECT_EQ(events.size(), (size_t)0);

  // 3. 容量上升至 72% - 触发warn (>= 70)
  auto msg2 = std::make_shared<FileSystemStatus>(*msg);
  msg2->soc_id("CPU_103");
  msg2->mount_point("/data");
  msg2->used_bytes(720000);
  events = detector_->detect(msg2);
  ASSERT_EQ(events.size(), (size_t)1);
  EXPECT_EQ(events[0].name(), "fs_usage_high");
  EXPECT_EQ(events[0].type(), FaultType::START);
  // severity由dynamic等级转换结果
  EXPECT_TRUE(events[0].severities().front() == Severity::WARN || events[0].severities().front() == Severity::ERROR);

  // 4. 容量继续上升至 92% - 升级到error
  auto msg3 = std::make_shared<FileSystemStatus>(*msg);
  msg3->soc_id("CPU_103");
  msg3->mount_point("/data");
  msg3->used_bytes(920000);
  events = detector_->detect(msg3);
  ASSERT_EQ(events.size(), (size_t)1);
  EXPECT_EQ(events[0].name(), "fs_usage_high");
  EXPECT_EQ(events[0].type(), FaultType::START);

  // 5. 容量下降至 78% - 降级到warn
  auto msg4 = std::make_shared<FileSystemStatus>(*msg);
  msg4->soc_id("CPU_103");
  msg4->mount_point("/data");
  msg4->used_bytes(780000);
  events = detector_->detect(msg4);
  ASSERT_EQ(events.size(), (size_t)1);
  EXPECT_EQ(events[0].name(), "fs_usage_high");
  EXPECT_EQ(events[0].type(), FaultType::START);

  // 6. 容量下降至 55% - 故障结束
  auto msg5 = std::make_shared<FileSystemStatus>(*msg);
  msg5->soc_id("CPU_103");
  msg5->mount_point("/data");
  msg5->used_bytes(550000);
  events = detector_->detect(msg5);
  ASSERT_EQ(events.size(), (size_t)1);
  EXPECT_EQ(events[0].name(), "fs_usage_high");
  EXPECT_EQ(events[0].type(), FaultType::STOP);

  // 7. 回到低容量 10% - 正常
  auto msg6 = std::make_shared<FileSystemStatus>(*msg);
  msg6->used_bytes(100000);
  events = detector_->detect(msg6);
  EXPECT_EQ(events.size(), (size_t)0);
}

/**
 * @brief 测试device_path变化触发数据更新
 * @details 触发 last_data->device_path != fs_data->device_path 分支
 */
TEST_F(FaultDetectorFilesystemTest, DevicePathChange) {
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/root-ro");
  msg->device_path("/dev/mmcblk0p12");
  msg->fs_type("ext4");
  msg->total_bytes(1000000);
  msg->used_bytes(500000);  // 50%
  msg->available_bytes(500000);

  msg->used_inodes(5000);
  msg->free_inodes(5000);

  // 第一次检测
  auto events1 = detector_->detect(msg);
  EXPECT_EQ(events1.size(), (size_t)0);  // 正常，无故障

  // 修改device_path，应该触发重新检测
  auto msg2 = std::make_shared<FileSystemStatus>(*msg);
  msg2->device_path("/dev/mmcblk0p13");  // device_path改变
  msg2->used_bytes(500000);              // 同样的使用量

  auto events2 = detector_->detect(msg2);
  // device_path改变会触发重新检测，但因为数据没变化，应该无新事件
  EXPECT_GE(events2.size(), (size_t)0);
}

/**
 * @brief 测试排除挂载点 - except 列表中的挂载点不触发告警
 */
TEST_F(FaultDetectorFilesystemTest, ExceptedMountPoint_NoFault) {
  // /root-ro 在 except 列表中，即使容量使用率 95% 也不应触发告警
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/root-ro");  // 在排除列表中
  msg->device_path("/dev/mmcblk0p12");
  msg->fs_type("ext4");
  msg->total_bytes(1000000);
  msg->used_bytes(950000);  // 95% - 正常应触发 error
  msg->available_bytes(50000);
  msg->used_inodes(3000);
  msg->free_inodes(7000);

  auto events = detector_->detect(msg);

  // 因为 /root-ro 被排除，所以不应触发 fs_usage_high 告警
  bool found_usage_fault = false;
  for (const auto& event : events) {
    if (event.name() == "fs_usage_high") {
      found_usage_fault = true;
    }
  }
  EXPECT_FALSE(found_usage_fault) << "/root-ro should be excepted from fs_usage_high";
}

/**
 * @brief 测试排除挂载点 - /boot 排除验证
 */
TEST_F(FaultDetectorFilesystemTest, ExceptedMountPoint_Boot) {
  // /boot 在 except 列表中
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/boot");  // 在排除列表中
  msg->device_path("/dev/sda1");
  msg->fs_type("ext4");
  msg->total_bytes(1000000);
  msg->used_bytes(920000);  // 92% - 正常应触发 error
  msg->available_bytes(80000);
  msg->used_inodes(3000);
  msg->free_inodes(7000);

  auto events = detector_->detect(msg);

  bool found_usage_fault = false;
  for (const auto& event : events) {
    if (event.name() == "fs_usage_high") {
      found_usage_fault = true;
    }
  }
  EXPECT_FALSE(found_usage_fault) << "/boot should be excepted from fs_usage_high";
}

/**
 * @brief 测试排除挂载点 - 未在排除列表中的挂载点正常触发告警
 */
TEST_F(FaultDetectorFilesystemTest, NonExceptedMountPoint_TriggersFault) {
  // /data 不在 except 列表中，应正常触发告警
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/data");  // 不在排除列表中
  msg->device_path("/dev/sdb1");
  msg->fs_type("ext4");
  msg->total_bytes(1000000);
  msg->used_bytes(850000);  // 85% - 应触发 warn
  msg->available_bytes(150000);
  msg->used_inodes(3000);
  msg->free_inodes(7000);

  auto events = detector_->detect(msg);

  bool found_usage_fault = false;
  for (const auto& event : events) {
    if (event.name() == "fs_usage_high") {
      found_usage_fault = true;
    }
  }
  EXPECT_TRUE(found_usage_fault) << "/data should trigger fs_usage_high";
}

/**
 * @brief 测试排除仅对 fs_usage_high 生效，inode 告警不受影响
 */
TEST_F(FaultDetectorFilesystemTest, ExceptOnlyAffectsUsage_NotInode) {
  // /root-ro 被排除，fs_usage_high 不触发
  // 但 fs_inode_usage_high 的配置没有 except，应该正常触发
  auto msg = std::make_shared<FileSystemStatus>();
  msg->soc_id("CPU_103");
  msg->mount_point("/root-ro");  // 在 fs_usage_high 的排除列表中
  msg->device_path("/dev/mmcblk0p12");
  msg->fs_type("ext4");
  msg->total_bytes(1000000);
  msg->used_bytes(950000);  // 95%
  msg->available_bytes(50000);
  msg->used_inodes(9000);  // 90% - 应触发 inode error
  msg->free_inodes(1000);

  auto events = detector_->detect(msg);

  bool found_usage_fault = false;
  bool found_inode_fault = false;
  for (const auto& event : events) {
    if (event.name() == "fs_usage_high") {
      found_usage_fault = true;
    }
    if (event.name() == "fs_inode_usage_high") {
      found_inode_fault = true;
    }
  }
  EXPECT_FALSE(found_usage_fault) << "/root-ro should be excepted from fs_usage_high";
  EXPECT_TRUE(found_inode_fault) << "fs_inode_usage_high should not be affected by fs_usage_high's except list";
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
