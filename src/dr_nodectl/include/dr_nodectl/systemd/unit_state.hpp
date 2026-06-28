#ifndef DR_NODECTL_SYSTEMD_UNIT_STATE_HPP_
#define DR_NODECTL_SYSTEMD_UNIT_STATE_HPP_

#include <cstdint>
#include <string>

namespace dr_nodectl {

struct UnitState {
    std::string active_state = "inactive";
    std::string sub_state = "dead";
    uint32_t main_pid = 0;
};

}  // namespace dr_nodectl

#endif  // DR_NODECTL_SYSTEMD_UNIT_STATE_HPP_
