#include "dr_nodectl/common/config.hpp"

#include <algorithm>
#include <fstream>

#include <yaml-cpp/yaml.h>

#include "dr_nodectl/common/logger.hpp"

namespace dr_nodectl {

namespace {

std::string Trim(std::string text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return "";
    }
    text.erase(0, first);
    const auto last = text.find_last_not_of(" \t\r\n");
    if (last == std::string::npos) {
        return "";
    }
    text.erase(last + 1);
    return text;
}

}  // namespace

Config& Config::Instance() {
    static Config instance;
    return instance;
}

bool Config::Load(const std::string& config_path) {
    os_type_ = ReadOSType();
    modules_.clear();

    std::ifstream file(config_path);
    if (!file.good()) {
        Logger::Instance().warn("Config file not found: %s, using defaults", config_path.c_str());
        FilterModulesByOS();
        return true;
    }

    try {
        YAML::Node root = YAML::LoadFile(config_path);
        if (!root["dr_nodectl"]) {
            Logger::Instance().warn("Missing dr_nodectl root, using defaults");
            FilterModulesByOS();
            return true;
        }

        const YAML::Node nodectl = root["dr_nodectl"];
        if (nodectl["dds"]) {
            const YAML::Node dds = nodectl["dds"];
            if (dds["domain_id"]) {
                domain_id_ = dds["domain_id"].as<int>();
            }
            if (dds["network_interface"]) {
                network_interface_ = dds["network_interface"].as<std::string>();
            }
            if (dds["service_topic"]) {
                service_topic_ = dds["service_topic"].as<std::string>();
            }
            if (dds["status_topic"]) {
                status_topic_ = dds["status_topic"].as<std::string>();
            }
        }

        if (nodectl["process"]) {
            const YAML::Node process = nodectl["process"];
            if (process["health_check_interval_ms"]) {
                health_check_interval_ms_ = process["health_check_interval_ms"].as<int>();
            }
            if (process["audit_interval_sec"]) {
                audit_interval_sec_ = process["audit_interval_sec"].as<int>();
            }
            if (process["startup_delay_sec"]) {
                startup_delay_sec_ = std::max(0, process["startup_delay_sec"].as<int>());
            }
            if (process["readiness_checks"]) {
                const YAML::Node rc = process["readiness_checks"];
                if (rc["network_interfaces"] && rc["network_interfaces"].IsSequence()) {
                    readiness_config_.network_interfaces.clear();
                    for (const auto& iface : rc["network_interfaces"]) {
                        readiness_config_.network_interfaces.push_back(iface.as<std::string>());
                    }
                }
                if (rc["ping_targets"] && rc["ping_targets"].IsSequence()) {
                    readiness_config_.ping_targets.clear();
                    for (const auto& target : rc["ping_targets"]) {
                        readiness_config_.ping_targets.push_back(target.as<std::string>());
                    }
                }
                if (rc["require_shm"]) {
                    readiness_config_.require_shm = rc["require_shm"].as<bool>();
                }
                if (rc["require_time_sync"]) {
                    readiness_config_.require_time_sync = rc["require_time_sync"].as<bool>();
                }
                if (rc["check_interval_sec"]) {
                    readiness_config_.check_interval_sec =
                        std::max(1, rc["check_interval_sec"].as<int>());
                }
                if (rc["multicast_route"]) {
                    readiness_config_.multicast_route = rc["multicast_route"].as<std::string>();
                }
                if (rc["multicast_interface"]) {
                    readiness_config_.multicast_interface = rc["multicast_interface"].as<std::string>();
                }
                if (rc["require_lo_multicast"]) {
                    readiness_config_.require_lo_multicast = rc["require_lo_multicast"].as<bool>();
                }
                if (rc["global_timeout_sec"]) {
                    readiness_config_.global_timeout_sec = 
                        std::max(0, rc["global_timeout_sec"].as<int>());
                }
            }
        }

        if (nodectl["modules"] && nodectl["modules"].IsSequence()) {
            for (const auto& module_node : nodectl["modules"]) {
                ModuleConfig module;
                if (module_node["name"]) {
                    module.name = module_node["name"].as<std::string>();
                }
                if (module_node["description"]) {
                    module.description = module_node["description"].as<std::string>();
                }
                if (module_node["unit_name"]) {
                    module.unit_name = module_node["unit_name"].as<std::string>();
                }
                if (module_node["enabled"]) {
                    module.enabled = module_node["enabled"].as<bool>();
                }
                if (module_node["autostart"]) {
                    module.autostart = module_node["autostart"].as<bool>();
                }
                if (module_node["supported_os"] && module_node["supported_os"].IsSequence()) {
                    module.supported_os.clear();
                    for (const auto& os : module_node["supported_os"]) {
                        module.supported_os.push_back(os.as<std::string>());
                    }
                }
                if (module_node["start_order"]) {
                    module.start_order = module_node["start_order"].as<int>();
                }
                if (module_node["pre_delay"]) {
                    module.pre_delay =
                        std::max(0, module_node["pre_delay"].as<int>());
                }
                if (module_node["cgroup"]) {
                    const YAML::Node cgroup = module_node["cgroup"];
                    if (cgroup["cpu_quota_percent"]) {
                        module.resource_config.cpu_quota_percent =
                            cgroup["cpu_quota_percent"].as<int>();
                    }
                    if (cgroup["cpu_weight"]) {
                        module.resource_config.cpu_weight =
                            cgroup["cpu_weight"].as<int>();
                    }
                    if (cgroup["allowed_cpus"]) {
                        module.resource_config.allowed_cpus =
                            cgroup["allowed_cpus"].as<std::string>();
                    }
                    if (cgroup["memory_max"]) {
                        module.resource_config.memory_max =
                            cgroup["memory_max"].as<uint64_t>();
                    }
                    if (cgroup["memory_high"]) {
                        module.resource_config.memory_high =
                            cgroup["memory_high"].as<uint64_t>();
                    }
                    if (cgroup["tasks_max"]) {
                        module.resource_config.tasks_max =
                            cgroup["tasks_max"].as<uint64_t>();
                    }
                    if (cgroup["nice"]) {
                        module.resource_config.nice =
                            cgroup["nice"].as<int>();
                    }
                    if (cgroup["io_weight"]) {
                        module.resource_config.io_weight =
                            cgroup["io_weight"].as<int>();
                    }
                }

                if (module.name.empty() || module.unit_name.empty()) {
                    Logger::Instance().warn("Skip invalid module with empty name or unit_name");
                    continue;
                }

                modules_.push_back(module);
            }
        }

        FilterModulesByOS();
        Logger::Instance().info("Environment detected -> Board: %s (via /opt/robot/os_type)", os_type_.c_str());
        Logger::Instance().info("Loaded dr_nodectl.yaml. %zu units matched for [%s].",
                                modules_.size(), os_type_.c_str());
        for (const auto& module : modules_) {
            Logger::Instance().info("  - %s (%s) ",
                                    module.name.c_str(),
                                    module.unit_name.c_str());
        }
        return true;
    } catch (const std::exception& e) {
        Logger::Instance().error("Failed to parse config: %s", e.what());
        FilterModulesByOS();
        return true;
    }
}

std::string Config::ReadOSType() {
    static const char* kOsTypeFile = "/opt/robot/os_type";
    std::ifstream file(kOsTypeFile);
    if (!file.good()) {
        Logger::Instance().warn("OS type file not found: %s", kOsTypeFile);
        return "";
    }

    std::string os_type;
    std::getline(file, os_type);
    return Trim(os_type);
}

void Config::FilterModulesByOS() {
    std::vector<ModuleConfig> filtered;
    for (const auto& module : modules_) {
        if (!module.enabled) {
            continue;
        }
        if (module.supported_os.empty()) {
            continue;
        }
        if (std::find(module.supported_os.begin(), module.supported_os.end(), os_type_) ==
            module.supported_os.end()) {
            continue;
        }
        filtered.push_back(module);
    }
    modules_ = std::move(filtered);
}

}  // namespace dr_nodectl
