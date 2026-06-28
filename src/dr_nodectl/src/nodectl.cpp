#include "dr_nodectl/nodectl.hpp"

#include <algorithm>
#include <csignal>
#include <thread>
#include <unistd.h>

#include "drdds/core/drdds_core.h"

#include "dr_nodectl/common/config.hpp"
#include "dr_nodectl/common/logger.hpp"
#include "dr_nodectl/common/types.hpp"
#include "dr_nodectl/core/readiness_checker.hpp"
#include "dr_nodectl/dds/dds_publisher.hpp"
#include "dr_nodectl/dds/dds_subscriber.hpp"
#include "dr_nodectl/systemd/systemd_gateway.hpp"

namespace dr_nodectl {

namespace {

}  // namespace

NodeCtl* NodeCtl::instance_ = nullptr;

NodeCtl::NodeCtl() {
    instance_ = this;
    module_manager_ = std::make_unique<ModuleManager>();
    command_queue_ = std::make_unique<CommandQueue>();
}

NodeCtl::~NodeCtl() {
    Stop();
    instance_ = nullptr;
}

bool NodeCtl::Init(const std::string& config_path) {
    auto& config = Config::Instance();
    if (!config.Load(config_path)) {
        Logger::Instance().error("Failed to load config");
        return false;
    }

    loop_interval_ms_ = std::max(100, config.GetHealthCheckIntervalMs());
    audit_interval_sec_ = std::max(1, config.GetAuditIntervalSec());
    last_audit_time_ = std::chrono::steady_clock::now();

    DrDDSManager::Init(config.GetDomainId(), config.GetNetworkInterface().c_str());

    systemd_gateway_ = std::make_unique<SystemdGateway>();
    if (!systemd_gateway_->Connect()) {
        return false;
    }

    RegisterModules();

    const auto registered_modules = module_manager_->GetRegisteredModules();

    for (const auto& module : registered_modules) {
        const bool subscribed = systemd_gateway_->Subscribe(
            module.unit_name,
            [this](const std::string& unit_name, const UnitState& state) {
                module_manager_->EnqueueUnitStateChange(unit_name, state);
            });
        if (!subscribed) {
            Logger::Instance().warn("Failed to subscribe unit %s", module.unit_name.c_str());
        }
    }

    module_manager_->InitAllModules(*systemd_gateway_);

    const int startup_delay = config.GetStartupDelaySec();
    if (startup_delay > 0) {
        Logger::Instance().info("[daemon] Waiting %ds before starting modules...", startup_delay);
        std::this_thread::sleep_for(std::chrono::seconds(startup_delay));
    }

    ReadinessChecker::Run(config.GetReadinessConfig());

    module_manager_->StartAutoModules(*systemd_gateway_);

    dds_subscriber_ = std::make_unique<DDSSubscriber>(command_queue_.get());
    if (!dds_subscriber_->Init(config.GetServiceTopic(),
                               config.GetNetworkInterface(),
                               config.GetDomainId())) {
        Logger::Instance().error("Failed to initialize DDS subscriber");
        return false;
    }

    dds_publisher_ = std::make_unique<DDSPublisher>();
    if (!dds_publisher_->Init(config.GetStatusTopic(), config.GetDomainId())) {
        Logger::Instance().error("Failed to initialize DDS publisher");
        return false;
    }

    std::signal(SIGINT, SignalHandler);
    std::signal(SIGTERM, SignalHandler);
    return true;
}

void NodeCtl::Run() {
    running_ = true;
    while (running_) {
        HandlePendingCommands();
        HandlePendingUnitUpdates();
        PublishStatus();
        AuditHealthIfNeeded();
        std::this_thread::sleep_for(std::chrono::milliseconds(loop_interval_ms_));
    }
}

void NodeCtl::Stop() {
    const bool was_running = running_.exchange(false);
    if (!was_running && !systemd_gateway_ && !dds_subscriber_ && !dds_publisher_) {
        return;
    }

    if (dds_subscriber_) {
        dds_subscriber_->Stop();
    }
    if (dds_publisher_) {
        dds_publisher_->Stop();
    }
    if (systemd_gateway_) {
        systemd_gateway_->Disconnect();
    }
}

void NodeCtl::RegisterModules() {
    const auto& modules = Config::Instance().GetModules();
    for (const auto& module : modules) {
        module_manager_->RegisterModule(module);
    }
}

void NodeCtl::HandlePendingCommands() {
    Command cmd;
    while (command_queue_->TryPop(cmd)) {
        uint32_t error_code = ErrorCode::SUCCESS;
        if (!module_manager_->ExecuteCommand(cmd, *systemd_gateway_, error_code)) {
            Logger::Instance().warn("Failed to execute command %s, error=0x%x",
                                    CommandToString(cmd).c_str(), error_code);
        }
    }
}

void NodeCtl::HandlePendingUnitUpdates() {
    module_manager_->DrainPendingStateChanges();
}

void NodeCtl::PublishStatus() {
    if (!dds_publisher_) {
        return;
    }
    const auto statuses = module_manager_->GetAllStatus();
    for (const auto& status : statuses) {
        dds_publisher_->PublishModuleStatus(status.name, status.state, status.error_code);
    }
}

void NodeCtl::AuditHealthIfNeeded() {
    const auto now = std::chrono::steady_clock::now();
    if (now - last_audit_time_ < std::chrono::seconds(audit_interval_sec_)) {
        return;
    }

    last_audit_time_ = now;
    const auto snapshot = module_manager_->BuildAuditSnapshot();
    if (snapshot.running == snapshot.total) {
        Logger::Instance().info("[audit] Health check pass: %d/%d units are active.",
                                snapshot.running, snapshot.total);
        return;
    }

    Logger::Instance().warn("[audit] Health check partial: %d/%d active.",
                            snapshot.running, snapshot.total);
    for (const auto& detail : snapshot.details) {
        Logger::Instance().warn("[audit]   - %s", detail.c_str());
    }
}

void NodeCtl::SignalHandler(int signum) {
    if (instance_ != nullptr) {
        Logger::Instance().info("Received signal %d, stopping...", signum);
        instance_->Stop();
    }
}

}  // namespace dr_nodectl
