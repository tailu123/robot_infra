#include "dr_nodectl/core/module_manager.hpp"

#include <algorithm>
#include <chrono>
#include <thread>

#include "dr_nodectl/common/logger.hpp"

namespace dr_nodectl {

namespace {

void LogPermissionHint(const std::string& unit_name) {
    Logger::Instance().warn(
        "[monitor] Unit '%s' cannot be controlled by the current process. "
        "Run dr_nodectl with sufficient systemd/polkit privileges, or disable autostart for this unit.",
        unit_name.c_str());
}

}  // namespace

void ModuleManager::RegisterModule(const ModuleConfig& config) {
    const auto [it, inserted] = modules_.emplace(config.name, ModuleEntry(config));
    if (!inserted) {
        Logger::Instance().warn("Skip duplicate module registration for %s", config.name.c_str());
        return;
    }
    unit_to_module_[config.unit_name] = config.name;
    registration_order_.push_back(config.name);
}

void ModuleManager::InitAllModules(SystemdGateway& gateway) {
    for (auto& entry : modules_) {
        auto& module = entry.second;
        UnitState state;
        if (gateway.GetUnitState(module.GetConfig().unit_name, state)) {
            module.UpdateUnitState(state);
        }
    }
}

void ModuleManager::StartAutoModules(SystemdGateway& gateway) {
    std::vector<ModuleEntry*> ordered;
    ordered.reserve(registration_order_.size());
    for (const auto& module_name : registration_order_) {
        auto it = modules_.find(module_name);
        if (it != modules_.end()) {
            ordered.push_back(&it->second);
        }
    }

    std::stable_sort(ordered.begin(), ordered.end(),
                     [](const ModuleEntry* lhs, const ModuleEntry* rhs) {
                         return lhs->GetConfig().start_order < rhs->GetConfig().start_order;
                     });

    for (auto* module : ordered) {
        const auto status = module->BuildStatus();
        if (!module->GetConfig().autostart) {
            continue;
        }

        if (status.active_state == "active") {
            Logger::Instance().info("[monitor] Unit '%s' already active. PID: %u",
                                    status.unit_name.c_str(), status.main_pid);
            continue;
        }

        uint32_t error_code = ErrorCode::SUCCESS;
        if (!StartModule(*module, gateway, true, error_code) &&
            error_code == ErrorCode::PERMISSION_DENIED) {
            LogPermissionHint(status.unit_name);
        }
    }
}

bool ModuleManager::ExecuteCommand(Command cmd, SystemdGateway& gateway, uint32_t& error_code) {
    error_code = ErrorCode::SUCCESS;
    if (cmd == Command::NOOP) {
        return true;
    }

    const std::string module_name = CommandToModuleName(cmd);
    ModuleEntry* module = FindModuleByName(module_name);
    if (module == nullptr) {
        error_code = ErrorCode::MODULE_NOT_FOUND;
        return false;
    }

    const Action action = CommandToAction(cmd);
    if (action == Action::START) {
        const bool started = StartModule(*module, gateway, false, error_code);
        if (!started && error_code == ErrorCode::PERMISSION_DENIED) {
            LogPermissionHint(module->GetConfig().unit_name);
        }
        return started;
    }

    Logger::Instance().info("[monitor] Stopping unit '%s' ",
                            module->GetConfig().unit_name.c_str());
    const auto result = gateway.StopUnit(module->GetConfig().unit_name);
    if (!result.success) {
        module->SetLastError(result.error_code);
        error_code = result.error_code;
        if (result.error_code == ErrorCode::PERMISSION_DENIED) {
            LogPermissionHint(module->GetConfig().unit_name);
        }
        return false;
    }
    module->ClearLastError();
    return true;
}

bool ModuleManager::StartModule(ModuleEntry& module,
                                SystemdGateway& gateway,
                                bool allow_pre_start_delay,
                                uint32_t& error_code) {
    error_code = ErrorCode::SUCCESS;

    const auto& config = module.GetConfig();
    if (config.resource_config.HasAnyLimit()) {
        const auto resource_result = resource_controller_.ApplyRuntimeLimits(config);
        if (!resource_result.success) {
            module.SetLastError(resource_result.error_code);
            error_code = resource_result.error_code;
            return false;
        }
    }

    module.ClearLastError();
    if (allow_pre_start_delay && config.pre_delay > 0) {
        Logger::Instance().info(
            "[monitor] Waiting %ds before starting unit '%s' ",
            config.pre_delay,
            config.unit_name.c_str());
        std::this_thread::sleep_for(std::chrono::seconds(config.pre_delay));
    }

    Logger::Instance().info("[monitor] Starting unit '%s' ",
                            config.unit_name.c_str());
    const auto result = gateway.StartUnit(config.unit_name);
    if (!result.success) {
        module.SetLastError(result.error_code);
        error_code = result.error_code;
        return false;
    }

    return true;
}

void ModuleManager::EnqueueUnitStateChange(const std::string& unit_name, const UnitState& state) {
    std::lock_guard<std::mutex> lock(event_mutex_);
    pending_events_.push(PendingUnitEvent{unit_name, state});
}

void ModuleManager::DrainPendingStateChanges() {
    std::queue<PendingUnitEvent> local_events;
    {
        std::lock_guard<std::mutex> lock(event_mutex_);
        std::swap(local_events, pending_events_);
    }

    while (!local_events.empty()) {
        PendingUnitEvent event = std::move(local_events.front());
        local_events.pop();

        ModuleEntry* module = FindModuleByUnit(event.unit_name);
        if (module == nullptr) {
            continue;
        }

        const auto transition = module->UpdateUnitState(event.state);
        if (!transition.changed) {
            continue;
        }

        const auto status = module->BuildStatus();
        if (status.state == ModuleState::RUNNING) {
            Logger::Instance().info("[monitor] Unit '%s' is active. PID: %u",
                                    status.unit_name.c_str(), status.main_pid);
            continue;
        }

        if (status.active_state == "failed" || status.sub_state == "failed") {
            Logger::Instance().warn("[monitor] Unit '%s' entered '%s/%s' state. Crash Count: %u",
                                    status.unit_name.c_str(),
                                    status.active_state.c_str(),
                                    status.sub_state.c_str(),
                                    status.crash_count);
            Logger::Instance().warn("[monitor] Use journalctl -u %s to inspect business logs.",
                                    status.unit_name.c_str());
        } else if (transition.state_changed) {
            Logger::Instance().info("[monitor] Unit '%s' is %s/%s",
                                    status.unit_name.c_str(),
                                    status.active_state.c_str(),
                                    status.sub_state.c_str());
        }
    }
}

std::vector<ModuleEntry::RuntimeStatus> ModuleManager::GetAllStatus() const {
    std::vector<ModuleEntry::RuntimeStatus> status_list;
    for (const auto& entry : modules_) {
        status_list.push_back(entry.second.BuildStatus());
    }
    return status_list;
}

ModuleManager::AuditSnapshot ModuleManager::BuildAuditSnapshot() const {
    AuditSnapshot snapshot;
    for (const auto& entry : modules_) {
        const auto status = entry.second.BuildStatus();
        snapshot.total++;
        if (status.state == ModuleState::RUNNING) {
            snapshot.running++;
            continue;
        }
        snapshot.details.push_back(status.unit_name + ": " + status.active_state + "/" + status.sub_state);
    }
    return snapshot;
}

std::vector<ModuleConfig> ModuleManager::GetRegisteredModules() const {
    std::vector<ModuleConfig> modules;
    for (const auto& entry : modules_) {
        modules.push_back(entry.second.GetConfig());
    }
    return modules;
}

ModuleEntry* ModuleManager::FindModuleByName(const std::string& name) {
    auto it = modules_.find(name);
    return it == modules_.end() ? nullptr : &it->second;
}

ModuleEntry* ModuleManager::FindModuleByUnit(const std::string& unit_name) {
    auto it = unit_to_module_.find(unit_name);
    if (it == unit_to_module_.end()) {
        return nullptr;
    }
    return FindModuleByName(it->second);
}

const ModuleEntry* ModuleManager::FindModuleByUnit(const std::string& unit_name) const {
    auto it = unit_to_module_.find(unit_name);
    if (it == unit_to_module_.end()) {
        return nullptr;
    }
    auto module_it = modules_.find(it->second);
    return module_it == modules_.end() ? nullptr : &module_it->second;
}

std::string ModuleManager::CommandToModuleName(Command cmd) const {
    switch (cmd) {
        case Command::START_GPS_NODE:
        case Command::STOP_GPS_NODE:
            return "gps_node";
        case Command::START_CPUNODE:
        case Command::STOP_CPUNODE:
            return "cpunode";
        case Command::START_YESENSE:
        case Command::STOP_YESENSE:
            return "yesense";
        case Command::START_BATTERY_NODE:
        case Command::STOP_BATTERY_NODE:
            return "battery_node";
        case Command::START_RSDRIVER:
        case Command::STOP_RSDRIVER:
            return "rsdriver";
        case Command::START_RL_DEPLOY:
        case Command::STOP_RL_DEPLOY:
            return "rl_deploy";
        case Command::START_BASIC_SERVER:
        case Command::STOP_BASIC_SERVER:
            return "basic_server";
        case Command::START_KEY_INPUT_NODE:
        case Command::STOP_KEY_INPUT_NODE:
            return "key_input_node";
        case Command::START_LED_NODE:
        case Command::STOP_LED_NODE:
            return "led_node";
        case Command::START_TOFCAMERA_NODE:
        case Command::STOP_TOFCAMERA_NODE:
            return "tofcamera_node";
        default:
            return "";
    }
}

Action ModuleManager::CommandToAction(Command cmd) const {
    switch (cmd) {
        case Command::START_GPS_NODE:
        case Command::START_CPUNODE:
        case Command::START_YESENSE:
        case Command::START_BATTERY_NODE:
        case Command::START_RSDRIVER:
        case Command::START_RL_DEPLOY:
        case Command::START_BASIC_SERVER:
        case Command::START_KEY_INPUT_NODE:
        case Command::START_LED_NODE:
        case Command::START_TOFCAMERA_NODE:
            return Action::START;
        case Command::STOP_GPS_NODE:
        case Command::STOP_CPUNODE:
        case Command::STOP_YESENSE:
        case Command::STOP_BATTERY_NODE:
        case Command::STOP_RSDRIVER:
        case Command::STOP_RL_DEPLOY:
        case Command::STOP_BASIC_SERVER:
        case Command::STOP_KEY_INPUT_NODE:
        case Command::STOP_LED_NODE:
        case Command::STOP_TOFCAMERA_NODE:
            return Action::STOP;
        default:
            return Action::START;
    }
}

}  // namespace dr_nodectl
