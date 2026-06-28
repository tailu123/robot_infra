#ifndef DR_NODECTL_COMMON_CONFIG_HPP_
#define DR_NODECTL_COMMON_CONFIG_HPP_

#include <string>
#include <vector>

#include "dr_nodectl/core/module_config.hpp"

namespace dr_nodectl {

struct ReadinessConfig {
    std::vector<std::string> network_interfaces;
    std::vector<std::string> ping_targets;
    bool require_shm = false;
    bool require_time_sync = false;
    int check_interval_sec = 3;
    // 组播路由配置
    std::string multicast_route;  // 例如: "239.255.0.0/24"
    std::string multicast_interface;  // 例如: "eth0"
    // lo 组播检查配置（lo + SHM 模式）
    bool require_lo_multicast = false;  // 是否检查 lo 组播功能
    // 全局超时配置
    int global_timeout_sec = 60;  // 全局最大等待时间（秒），0表示不限制
};

class Config {
public:
    static Config& Instance();

    bool Load(const std::string& config_path);

    int GetDomainId() const { return domain_id_; }
    std::string GetNetworkInterface() const { return network_interface_; }
    std::string GetServiceTopic() const { return service_topic_; }
    std::string GetStatusTopic() const { return status_topic_; }
    int GetHealthCheckIntervalMs() const { return health_check_interval_ms_; }
    int GetAuditIntervalSec() const { return audit_interval_sec_; }
    int GetStartupDelaySec() const { return startup_delay_sec_; }
    const ReadinessConfig& GetReadinessConfig() const { return readiness_config_; }
    std::string GetOSType() const { return os_type_; }
    const std::vector<ModuleConfig>& GetModules() const { return modules_; }

private:
    Config() = default;
    std::string ReadOSType();
    void FilterModulesByOS();

    int domain_id_ = 0;
    std::string network_interface_ = "eth1";
    std::string service_topic_ = "/NODECTL_CMD";
    std::string status_topic_ = "/NODECTL_STATUS";
    int health_check_interval_ms_ = 1000;
    int audit_interval_sec_ = 30;
    int startup_delay_sec_ = 0;
    std::string os_type_;
    ReadinessConfig readiness_config_;
    std::vector<ModuleConfig> modules_;
};

}  // namespace dr_nodectl

#endif  // DR_NODECTL_COMMON_CONFIG_HPP_
