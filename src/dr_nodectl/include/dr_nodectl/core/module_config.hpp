#ifndef DR_NODECTL_CORE_MODULE_CONFIG_HPP_
#define DR_NODECTL_CORE_MODULE_CONFIG_HPP_

#include <string>
#include <vector>

#include "dr_nodectl/core/resource_config.hpp"

namespace dr_nodectl {

struct ModuleConfig {
    std::string name;
    std::string description;
    std::string unit_name;
    bool enabled = true;
    bool autostart = true;
    std::vector<std::string> supported_os;
    int start_order = 0;
    int pre_delay = 0;
    ResourceConfig resource_config;
};

}  // namespace dr_nodectl

#endif  // DR_NODECTL_CORE_MODULE_CONFIG_HPP_
