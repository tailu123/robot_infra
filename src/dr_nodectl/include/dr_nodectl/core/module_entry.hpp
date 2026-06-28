#ifndef DR_NODECTL_CORE_MODULE_ENTRY_HPP_
#define DR_NODECTL_CORE_MODULE_ENTRY_HPP_

#include <chrono>
#include <cstdint>
#include <string>

#include "dr_nodectl/common/types.hpp"
#include "dr_nodectl/core/module_config.hpp"
#include "dr_nodectl/systemd/unit_state.hpp"

namespace dr_nodectl {

class ModuleEntry {
public:
    struct TransitionResult {
        bool changed = false;
        bool state_changed = false;
        ModuleState old_state = ModuleState::STOPPED;
        ModuleState new_state = ModuleState::STOPPED;
    };

    struct RuntimeStatus {
        std::string name;
        std::string description;
        std::string unit_name;
        ModuleState state = ModuleState::STOPPED;
        uint32_t error_code = ErrorCode::SUCCESS;
        uint32_t main_pid = 0;
        uint32_t crash_count = 0;
        uint64_t uptime_sec = 0;
        std::string last_exit_reason = "-";
        std::string active_state = "inactive";
        std::string sub_state = "dead";
    };

    explicit ModuleEntry(const ModuleConfig& config);

    const ModuleConfig& GetConfig() const { return config_; }
    ModuleState GetState() const { return state_; }
    const UnitState& GetUnitState() const { return unit_state_; }
    RuntimeStatus BuildStatus() const;
    TransitionResult UpdateUnitState(const UnitState& new_state);
    void SetLastError(uint32_t error_code);
    void ClearLastError();

private:
    ModuleState MapUnitState(const UnitState& state) const;

    ModuleConfig config_;
    UnitState unit_state_;
    ModuleState state_ = ModuleState::STOPPED;
    uint32_t last_error_code_ = ErrorCode::SUCCESS;
    uint32_t crash_count_ = 0;
    std::string last_exit_reason_ = "-";
    std::chrono::steady_clock::time_point last_active_transition_time_{};
};

}  // namespace dr_nodectl

#endif  // DR_NODECTL_CORE_MODULE_ENTRY_HPP_
