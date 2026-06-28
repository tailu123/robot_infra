#ifndef DR_NODECTL_NODECTL_HPP_
#define DR_NODECTL_NODECTL_HPP_

#include <atomic>
#include <chrono>
#include <memory>
#include <string>

#include "dr_nodectl/core/command_queue.hpp"
#include "dr_nodectl/core/module_manager.hpp"

namespace dr_nodectl {

class DDSSubscriber;
class DDSPublisher;
class SystemdGateway;

class NodeCtl {
public:
    NodeCtl();
    ~NodeCtl();

    bool Init(const std::string& config_path = "");
    void Run();
    void Stop();

private:
    void RegisterModules();
    void HandlePendingCommands();
    void HandlePendingUnitUpdates();
    void PublishStatus();
    void AuditHealthIfNeeded();

    static void SignalHandler(int signum);

    std::unique_ptr<ModuleManager> module_manager_;
    std::unique_ptr<CommandQueue> command_queue_;
    std::unique_ptr<SystemdGateway> systemd_gateway_;
    std::unique_ptr<DDSSubscriber> dds_subscriber_;
    std::unique_ptr<DDSPublisher> dds_publisher_;
    std::atomic<bool> running_{false};
    int loop_interval_ms_ = 1000;
    int audit_interval_sec_ = 30;
    std::chrono::steady_clock::time_point last_audit_time_{};

    static NodeCtl* instance_;
};

}  // namespace dr_nodectl

#endif  // DR_NODECTL_NODECTL_HPP_
