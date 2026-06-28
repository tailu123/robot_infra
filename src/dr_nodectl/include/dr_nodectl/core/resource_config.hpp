#ifndef DR_NODECTL_CORE_RESOURCE_CONFIG_HPP_
#define DR_NODECTL_CORE_RESOURCE_CONFIG_HPP_

#include <cstdint>
#include <optional>
#include <string>

namespace dr_nodectl {

struct ResourceConfig {
    std::optional<int> cpu_quota_percent;
    std::optional<int> cpu_weight;
    std::optional<std::string> allowed_cpus;
    std::optional<uint64_t> memory_max;
    std::optional<uint64_t> memory_high;
    std::optional<uint64_t> tasks_max;
    std::optional<int> nice;
    std::optional<int> io_weight;

    bool HasAnyLimit() const {
        return cpu_quota_percent.has_value() || cpu_weight.has_value() ||
               allowed_cpus.has_value() ||
               memory_max.has_value() || memory_high.has_value() ||
               tasks_max.has_value() || nice.has_value() ||
               io_weight.has_value();
    }
};

}  // namespace dr_nodectl

#endif  // DR_NODECTL_CORE_RESOURCE_CONFIG_HPP_
