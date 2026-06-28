#ifndef DR_NODECTL_CORE_RESOURCE_CONTROLLER_HPP_
#define DR_NODECTL_CORE_RESOURCE_CONTROLLER_HPP_

#include "dr_nodectl/common/types.hpp"
#include "dr_nodectl/core/module_config.hpp"

namespace dr_nodectl {

class ResourceController {
public:
    OperationResult ApplyRuntimeLimits(const ModuleConfig& config) const;
};

}  // namespace dr_nodectl

#endif  // DR_NODECTL_CORE_RESOURCE_CONTROLLER_HPP_
