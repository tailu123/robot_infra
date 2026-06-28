#include "dr_nodectl/core/module_entry.hpp"

namespace dr_nodectl {

ModuleEntry::ModuleEntry(const ModuleConfig& config) : config_(config) {}

ModuleEntry::RuntimeStatus ModuleEntry::BuildStatus() const {
    RuntimeStatus status;
    status.name = config_.name;
    status.description = config_.description;
    status.unit_name = config_.unit_name;
    status.state = state_;
    status.error_code = last_error_code_;
    status.main_pid = unit_state_.main_pid;
    status.crash_count = crash_count_;
    status.last_exit_reason = last_exit_reason_;
    status.active_state = unit_state_.active_state;
    status.sub_state = unit_state_.sub_state;

    if (state_ == ModuleState::RUNNING) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - last_active_transition_time_);
        status.uptime_sec = static_cast<uint64_t>(elapsed.count());
    }

    return status;
}

ModuleEntry::TransitionResult ModuleEntry::UpdateUnitState(const UnitState& new_state) {
    TransitionResult result;
    const ModuleState old_state = state_;
    const ModuleState new_module_state = MapUnitState(new_state);

    if (unit_state_.active_state == new_state.active_state &&
        unit_state_.sub_state == new_state.sub_state &&
        unit_state_.main_pid == new_state.main_pid) {
        return result;
    }

    result.changed = true;
    unit_state_ = new_state;
    state_ = new_module_state;

    if (old_state != new_module_state) {
        result.state_changed = true;
        result.old_state = old_state;
        result.new_state = new_module_state;
    }

    if (old_state == ModuleState::RUNNING && new_module_state == ModuleState::STOPPED) {
        if (new_state.active_state == "failed" || new_state.sub_state == "failed") {
            ++crash_count_;
            last_exit_reason_ = "failed";
        } else {
            last_exit_reason_ = new_state.active_state + "/" + new_state.sub_state;
        }
    }

    if (new_module_state == ModuleState::RUNNING) {
        last_active_transition_time_ = std::chrono::steady_clock::now();
        last_exit_reason_ = "-";
        last_error_code_ = ErrorCode::SUCCESS;
    }

    return result;
}

void ModuleEntry::SetLastError(uint32_t error_code) {
    last_error_code_ = error_code;
}

void ModuleEntry::ClearLastError() {
    last_error_code_ = ErrorCode::SUCCESS;
}

ModuleState ModuleEntry::MapUnitState(const UnitState& state) const {
    return state.active_state == "active" ? ModuleState::RUNNING : ModuleState::STOPPED;
}

}  // namespace dr_nodectl
