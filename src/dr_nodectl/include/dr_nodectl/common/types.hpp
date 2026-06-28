#ifndef DR_NODECTL_COMMON_TYPES_HPP_
#define DR_NODECTL_COMMON_TYPES_HPP_

#include <cstdint>
#include <string>

namespace dr_nodectl {

struct OperationResult {
    bool success = false;
    uint32_t error_code = 0;
    std::string error_name;
    std::string error_message;
};

enum class ModuleState : int32_t {
    STOPPED = 0,
    RUNNING = 1,
};

enum class Action : int32_t {
    START = 0,
    STOP = 1,
};

enum class Command : int32_t {
    NOOP = 0,
    START_GPS_NODE = 1,
    STOP_GPS_NODE = 2,
    START_CPUNODE = 3,
    STOP_CPUNODE = 4,
    START_YESENSE = 5,
    STOP_YESENSE = 6,
    START_BATTERY_NODE = 7,
    STOP_BATTERY_NODE = 8,
    START_RSDRIVER = 9,
    STOP_RSDRIVER = 10,
    START_RL_DEPLOY = 11,
    STOP_RL_DEPLOY = 12,
    START_BASIC_SERVER = 13,
    STOP_BASIC_SERVER = 14,
    START_KEY_INPUT_NODE = 15,
    STOP_KEY_INPUT_NODE = 16,
    START_LED_NODE = 17,
    STOP_LED_NODE = 18,
    START_TOFCAMERA_NODE = 19,
    STOP_TOFCAMERA_NODE = 20,
};

namespace ErrorCode {
constexpr uint32_t SUCCESS = 0x0000;
constexpr uint32_t SYSTEMCTL_CONNECT_FAILED = 0x5001;
constexpr uint32_t SYSTEMCTL_CALL_FAILED = 0x5002;
constexpr uint32_t UNIT_NOT_FOUND = 0x5003;
constexpr uint32_t INVALID_COMMAND = 0x5004;
constexpr uint32_t MODULE_NOT_FOUND = 0x5005;
constexpr uint32_t PERMISSION_DENIED = 0x5006;
constexpr uint32_t RESOURCE_APPLY_FAILED = 0x5007;
}

inline std::string StateToString(ModuleState state) {
    switch (state) {
        case ModuleState::RUNNING: return "RUNNING";
        case ModuleState::STOPPED: return "STOPPED";
        default: return "UNKNOWN";
    }
}

inline std::string ActionToString(Action action) {
    switch (action) {
        case Action::START: return "START";
        case Action::STOP: return "STOP";
        default: return "UNKNOWN";
    }
}

inline std::string CommandToString(Command cmd) {
    switch (cmd) {
        case Command::NOOP: return "NOOP";
        case Command::START_GPS_NODE: return "START_GPS_NODE";
        case Command::STOP_GPS_NODE: return "STOP_GPS_NODE";
        case Command::START_CPUNODE: return "START_CPUNODE";
        case Command::STOP_CPUNODE: return "STOP_CPUNODE";
        case Command::START_YESENSE: return "START_YESENSE";
        case Command::STOP_YESENSE: return "STOP_YESENSE";
        case Command::START_BATTERY_NODE: return "START_BATTERY_NODE";
        case Command::STOP_BATTERY_NODE: return "STOP_BATTERY_NODE";
        case Command::START_RSDRIVER: return "START_RSDRIVER";
        case Command::STOP_RSDRIVER: return "STOP_RSDRIVER";
        case Command::START_RL_DEPLOY: return "START_RL_DEPLOY";
        case Command::STOP_RL_DEPLOY: return "STOP_RL_DEPLOY";
        case Command::START_BASIC_SERVER: return "START_BASIC_SERVER";
        case Command::STOP_BASIC_SERVER: return "STOP_BASIC_SERVER";
        case Command::START_KEY_INPUT_NODE: return "START_KEY_INPUT_NODE";
        case Command::STOP_KEY_INPUT_NODE: return "STOP_KEY_INPUT_NODE";
        case Command::START_LED_NODE: return "START_LED_NODE";
        case Command::STOP_LED_NODE: return "STOP_LED_NODE";
        case Command::START_TOFCAMERA_NODE: return "START_TOFCAMERA_NODE";
        case Command::STOP_TOFCAMERA_NODE: return "STOP_TOFCAMERA_NODE";
        default: return "UNKNOWN_COMMAND";
    }
}

inline bool IsValidCommand(int32_t cmd) {
    return cmd >= static_cast<int32_t>(Command::NOOP) &&
           cmd <= static_cast<int32_t>(Command::STOP_TOFCAMERA_NODE);
}

}  // namespace dr_nodectl

#endif  // DR_NODECTL_COMMON_TYPES_HPP_
