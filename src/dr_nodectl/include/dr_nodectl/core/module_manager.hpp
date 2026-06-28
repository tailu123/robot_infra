#ifndef DR_NODECTL_CORE_MODULE_MANAGER_HPP_
#define DR_NODECTL_CORE_MODULE_MANAGER_HPP_

#include <mutex>
#include <queue>
#include <string>
#include <unordered_map>
#include <vector>

#include "dr_nodectl/common/types.hpp"
#include "dr_nodectl/core/module_entry.hpp"
#include "dr_nodectl/core/resource_controller.hpp"
#include "dr_nodectl/systemd/systemd_gateway.hpp"

namespace dr_nodectl {

class ModuleManager {
public:
    struct AuditSnapshot {
        int running = 0;
        int total = 0;
        std::vector<std::string> details;
    };

    void RegisterModule(const ModuleConfig& config);
    void InitAllModules(SystemdGateway& gateway);
    void StartAutoModules(SystemdGateway& gateway);
    bool ExecuteCommand(Command cmd, SystemdGateway& gateway, uint32_t& error_code);
    void EnqueueUnitStateChange(const std::string& unit_name, const UnitState& state);
    void DrainPendingStateChanges();

    std::vector<ModuleEntry::RuntimeStatus> GetAllStatus() const;
    AuditSnapshot BuildAuditSnapshot() const;
    std::vector<ModuleConfig> GetRegisteredModules() const;

private:
    struct PendingUnitEvent {
        std::string unit_name;
        UnitState state;
    };

    ModuleEntry* FindModuleByName(const std::string& name);
    ModuleEntry* FindModuleByUnit(const std::string& unit_name);
    const ModuleEntry* FindModuleByUnit(const std::string& unit_name) const;
    std::string CommandToModuleName(Command cmd) const;
    Action CommandToAction(Command cmd) const;
    bool StartModule(ModuleEntry& module,
                     SystemdGateway& gateway,
                     bool allow_pre_start_delay,
                     uint32_t& error_code);

    std::unordered_map<std::string, ModuleEntry> modules_;
    std::unordered_map<std::string, std::string> unit_to_module_;
    std::vector<std::string> registration_order_;
    ResourceController resource_controller_;
    mutable std::mutex event_mutex_;
    std::queue<PendingUnitEvent> pending_events_;
};

}  // namespace dr_nodectl

#endif  // DR_NODECTL_CORE_MODULE_MANAGER_HPP_
