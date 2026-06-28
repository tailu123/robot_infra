#include "dr_nodectl/dds/dds_subscriber.hpp"

#include "dr_nodectl/common/logger.hpp"
#include "dr_nodectl/core/command_queue.hpp"

namespace dr_nodectl {

DDSSubscriber::DDSSubscriber(CommandQueue* command_queue) : command_queue_(command_queue) {}

DDSSubscriber::~DDSSubscriber() {
    Stop();
}

bool DDSSubscriber::Init(const std::string& service_name,
                         const std::string& network_interface,
                         int domain_id) {
    service_name_ = service_name;
    network_interface_ = network_interface;
    domain_id_ = domain_id;

    try {
        server_channel_ = std::make_unique<ChannelServerStdSrvInt32>(
            std::bind(&DDSSubscriber::ServiceCallback, this, std::placeholders::_1, std::placeholders::_2),
            service_name_,
            network_interface_);
        return true;
    } catch (const std::exception& e) {
        Logger::Instance().error("Failed to initialize DDS Subscriber: %s", e.what());
        return false;
    }
}

void DDSSubscriber::Stop() {
    if (server_channel_) {
        server_channel_.reset();
    }
}

void DDSSubscriber::ServiceCallback(const drdds::srv::StdSrvInt32_Request* req,
                                    drdds::srv::StdSrvInt32_Response* res) {
    const int32_t cmd_value = req->command();
    if (!IsValidCommand(cmd_value)) {
        Logger::Instance().warn("Invalid DDS command received: %d", cmd_value);
        res->result(0);
        return;
    }

    const Command cmd = static_cast<Command>(cmd_value);
    Logger::Instance().info("DDS command received: %s", CommandToString(cmd).c_str());

    if (command_queue_ == nullptr) {
        Logger::Instance().error("Command queue is null");
        res->result(0);
        return;
    }

    command_queue_->Push(cmd);
    res->result(1);
}

}  // namespace dr_nodectl
