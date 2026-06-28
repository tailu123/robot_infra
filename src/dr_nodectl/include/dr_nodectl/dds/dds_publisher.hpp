#ifndef DR_NODECTL_DDS_DDS_PUBLISHER_HPP_
#define DR_NODECTL_DDS_DDS_PUBLISHER_HPP_

#include <memory>
#include <string>
#include <unordered_map>

#include "drdds/core/drdds_core.h"

#include "dr_nodectl/common/types.hpp"

namespace dr_nodectl {

class DDSPublisher {
public:
    bool Init(const std::string& base_topic, int domain_id);
    void Stop();
    void PublishModuleStatus(const std::string& module_name,
                             ModuleState state,
                             uint32_t error_code);

private:
    ChannelStdStatus* GetOrCreatePublisher(const std::string& module_name);

    std::string base_topic_;
    int domain_id_ = 0;
    std::unordered_map<std::string, std::unique_ptr<ChannelStdStatus>> publishers_;
};

}  // namespace dr_nodectl

#endif  // DR_NODECTL_DDS_DDS_PUBLISHER_HPP_
