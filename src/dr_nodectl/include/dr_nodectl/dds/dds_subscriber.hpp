#ifndef DR_NODECTL_DDS_DDS_SUBSCRIBER_HPP_
#define DR_NODECTL_DDS_DDS_SUBSCRIBER_HPP_

#include <memory>
#include <string>

#include "drdds/core/drdds_core.h"

#include "dr_nodectl/common/types.hpp"

namespace dr_nodectl {

class CommandQueue;

class DDSSubscriber {
public:
    explicit DDSSubscriber(CommandQueue* command_queue);
    ~DDSSubscriber();

    bool Init(const std::string& service_name,
              const std::string& network_interface,
              int domain_id);
    void Stop();

private:
    void ServiceCallback(const drdds::srv::StdSrvInt32_Request* req,
                         drdds::srv::StdSrvInt32_Response* res);

    CommandQueue* command_queue_;
    std::unique_ptr<ChannelServerStdSrvInt32> server_channel_;
    std::string service_name_;
    std::string network_interface_;
    int domain_id_ = 0;
};

}  // namespace dr_nodectl

#endif  // DR_NODECTL_DDS_DDS_SUBSCRIBER_HPP_
