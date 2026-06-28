#include "dr_nodectl/dds/dds_publisher.hpp"

#include "dr_nodectl/common/logger.hpp"

namespace dr_nodectl {

bool DDSPublisher::Init(const std::string& base_topic, int domain_id) {
    base_topic_ = base_topic;
    domain_id_ = domain_id;
    return true;
}

void DDSPublisher::Stop() {
    publishers_.clear();
}

void DDSPublisher::PublishModuleStatus(const std::string& module_name,
                                      ModuleState state,
                                      uint32_t error_code) {
    try {
        auto* publisher = GetOrCreatePublisher(module_name);
        if (publisher == nullptr) {
            return;
        }

        drdds::msg::StdStatus msg;
        msg.state(static_cast<int32_t>(state));
        msg.error_code(error_code);
        publisher->Write(&msg);
    } catch (const std::exception& e) {
        Logger::Instance().error("Failed to publish status for %s: %s",
                                 module_name.c_str(), e.what());
    }
}

ChannelStdStatus* DDSPublisher::GetOrCreatePublisher(const std::string& module_name) {
    auto it = publishers_.find(module_name);
    if (it != publishers_.end()) {
        return it->second.get();
    }

    const std::string topic = base_topic_ + "/" + module_name;
    try {
        auto publisher = std::make_unique<ChannelStdStatus>(topic, domain_id_);
        ChannelStdStatus* ptr = publisher.get();
        publishers_[module_name] = std::move(publisher);
        return ptr;
    } catch (const std::exception& e) {
        Logger::Instance().error("Failed to create publisher for %s: %s",
                                 module_name.c_str(), e.what());
        return nullptr;
    }
}

}  // namespace dr_nodectl
