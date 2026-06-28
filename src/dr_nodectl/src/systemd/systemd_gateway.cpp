#include "dr_nodectl/systemd/systemd_gateway.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <sys/wait.h>
#include <utility>
#include <vector>

#include "dr_nodectl/common/logger.hpp"
#include "dr_nodectl/common/types.hpp"

namespace dr_nodectl {

namespace {

struct CommandOutput {
    int exit_code = 0;
    std::string output;
};

std::string Trim(std::string text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return "";
    }
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::string ShellEscape(const std::string& value) {
    std::string escaped = "'";
    for (const char ch : value) {
        if (ch == '\'') {
            escaped += "'\\''";
            continue;
        }
        escaped += ch;
    }
    escaped += "'";
    return escaped;
}

CommandOutput RunCommand(const std::string& command) {
    CommandOutput result;
    std::array<char, 256> buffer{};
    FILE* pipe = ::popen(command.c_str(), "r");
    if (pipe == nullptr) {
        result.exit_code = -1;
        result.output = "popen failed";
        return result;
    }

    while (std::fgets(buffer.data(), static_cast<int>(buffer.size()), pipe) != nullptr) {
        result.output.append(buffer.data());
    }

    const int status = ::pclose(pipe);
    if (status == -1) {
        result.exit_code = -1;
        if (result.output.empty()) {
            result.output = "pclose failed";
        }
        return result;
    }

    if (WIFEXITED(status)) {
        result.exit_code = WEXITSTATUS(status);
    } else {
        result.exit_code = status;
    }
    return result;
}

bool ContainsText(const std::string& text, const char* pattern) {
    return text.find(pattern) != std::string::npos;
}

bool IsPermissionDenied(const std::string& details) {
    return ContainsText(details, "Access denied") ||
           ContainsText(details, "access denied") ||
           ContainsText(details, "permission denied") ||
           ContainsText(details, "Interactive authentication required") ||
           ContainsText(details, "Authentication is required");
}

bool IsUnitNotFound(const std::string& details) {
    return ContainsText(details, "not found") ||
           ContainsText(details, "not be found") ||
           ContainsText(details, "not loaded");
}

bool ParseUint32(const std::string& text, uint32_t& value) {
    try {
        value = static_cast<uint32_t>(std::stoul(text));
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool ParseShowOutput(const std::string& output, UnitState& out, uint32_t& error_code) {
    std::istringstream stream(output);
    std::string line;
    std::string load_state;
    bool has_active_state = false;
    bool has_sub_state = false;

    while (std::getline(stream, line)) {
        line = Trim(line);
        if (line.empty()) {
            continue;
        }

        const auto separator = line.find('=');
        if (separator == std::string::npos) {
            continue;
        }

        const std::string key = line.substr(0, separator);
        const std::string value = line.substr(separator + 1);
        if (key == "LoadState") {
            load_state = value;
            continue;
        }
        if (key == "ActiveState") {
            out.active_state = value;
            has_active_state = true;
            continue;
        }
        if (key == "SubState") {
            out.sub_state = value;
            has_sub_state = true;
            continue;
        }
        if (key == "MainPID") {
            uint32_t main_pid = 0;
            if (ParseUint32(value, main_pid)) {
                out.main_pid = main_pid;
            }
        }
    }

    if (load_state == "not-found") {
        error_code = ErrorCode::UNIT_NOT_FOUND;
        return false;
    }

    if (!has_active_state || !has_sub_state) {
        error_code = ErrorCode::SYSTEMCTL_CALL_FAILED;
        return false;
    }

    error_code = ErrorCode::SUCCESS;
    return true;
}

bool UnitStateEquals(const UnitState& lhs, const UnitState& rhs) {
    return lhs.active_state == rhs.active_state &&
           lhs.sub_state == rhs.sub_state &&
           lhs.main_pid == rhs.main_pid;
}

}  // namespace

bool SystemdGateway::Connect() {
    const auto version_result = RunCommand("systemctl --version 2>&1");
    if (version_result.exit_code != 0) {
        Logger::Instance().error(ErrorCode::SYSTEMCTL_CONNECT_FAILED,
                                 "[daemon] Failed to initialize systemctl backend: %s",
                                 Trim(version_result.output).c_str());
        return false;
    }

    running_ = true;
    poll_thread_ = std::thread(&SystemdGateway::PollLoop, this);
    return true;
}

void SystemdGateway::Disconnect() {
    running_ = false;
    if (poll_thread_.joinable()) {
        poll_thread_.join();
    }

    std::lock_guard<std::mutex> lock(mutex_);
    subscriptions_.clear();
}

OperationResult SystemdGateway::StartUnit(const std::string& unit_name) {
    return RunUnitMethod("start", unit_name);
}

OperationResult SystemdGateway::StopUnit(const std::string& unit_name) {
    return RunUnitMethod("stop", unit_name);
}

OperationResult SystemdGateway::RestartUnit(const std::string& unit_name) {
    return RunUnitMethod("restart", unit_name);
}

OperationResult SystemdGateway::RunUnitMethod(const char* method_name,
                                              const std::string& unit_name) {
    const std::string command =
        "systemctl " + std::string(method_name) + " " + ShellEscape(unit_name) + " 2>&1";
    const auto result = RunCommand(command);
    if (result.exit_code == 0) {
        return OperationResult{true, ErrorCode::SUCCESS, "", ""};
    }
    return BuildOperationError(unit_name, method_name, result.output, result.exit_code);
}

OperationResult SystemdGateway::BuildOperationError(const std::string& unit_name,
                                                    const char* action,
                                                    const std::string& details,
                                                    int exit_code) {
    OperationResult result;
    result.success = false;
    result.error_name = "systemctl";
    result.error_message = Trim(details);

    if (IsPermissionDenied(result.error_message)) {
        result.error_code = ErrorCode::PERMISSION_DENIED;
    } else if (IsUnitNotFound(result.error_message)) {
        result.error_code = ErrorCode::UNIT_NOT_FOUND;
    } else {
        result.error_code = ErrorCode::SYSTEMCTL_CALL_FAILED;
    }

    Logger::Instance().error(result.error_code,
                             "%s failed for %s (exit=%d): %s",
                             action,
                             unit_name.c_str(),
                             exit_code,
                             result.error_message.c_str());
    return result;
}

bool SystemdGateway::GetUnitState(const std::string& unit_name, UnitState& out) {
    return FetchUnitState(unit_name, out);
}

bool SystemdGateway::Subscribe(const std::string& unit_name, StateCallback cb) {
    UnitState initial_state;
    if (!FetchUnitState(unit_name, initial_state)) {
        return false;
    }

    StateCallback callback_copy = cb;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        UnitSubscription& subscription = subscriptions_[unit_name];
        subscription.callback = std::move(cb);
        subscription.last_state = initial_state;
        subscription.has_last_state = true;
    }

    if (callback_copy) {
        callback_copy(unit_name, initial_state);
    }
    return true;
}

void SystemdGateway::Unsubscribe(const std::string& unit_name) {
    std::lock_guard<std::mutex> lock(mutex_);
    subscriptions_.erase(unit_name);
}

bool SystemdGateway::FetchUnitState(const std::string& unit_name, UnitState& out) {
    const std::string command =
        "systemctl show " + ShellEscape(unit_name) +
        " --property=LoadState --property=ActiveState --property=SubState --property=MainPID"
        " --no-page 2>&1";
    const auto result = RunCommand(command);
    if (result.exit_code != 0) {
        const auto error = BuildOperationError(unit_name, "show", result.output, result.exit_code);
        Logger::Instance().error(error.error_code,
                                 "GetUnitState failed for %s: %s",
                                 unit_name.c_str(),
                                 error.error_message.c_str());
        return false;
    }

    uint32_t error_code = ErrorCode::SUCCESS;
    UnitState state;
    if (!ParseShowOutput(result.output, state, error_code)) {
        Logger::Instance().error(error_code,
                                 "GetUnitState failed for %s: %s",
                                 unit_name.c_str(),
                                 Trim(result.output).c_str());
        return false;
    }

    out = std::move(state);
    return true;
}

void SystemdGateway::PollLoop() {
    while (running_) {
        std::vector<std::string> unit_names;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            unit_names.reserve(subscriptions_.size());
            for (const auto& entry : subscriptions_) {
                unit_names.push_back(entry.first);
            }
        }

        for (const auto& unit_name : unit_names) {
            UnitState state;
            if (!FetchUnitState(unit_name, state)) {
                continue;
            }

            StateCallback callback;
            bool state_changed = false;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                auto it = subscriptions_.find(unit_name);
                if (it == subscriptions_.end()) {
                    continue;
                }
                if (!it->second.has_last_state || !UnitStateEquals(it->second.last_state, state)) {
                    it->second.last_state = state;
                    it->second.has_last_state = true;
                    callback = it->second.callback;
                    state_changed = true;
                }
            }

            if (state_changed && callback) {
                callback(unit_name, state);
            }
        }

        std::this_thread::sleep_for(poll_interval_);
    }
}

}  // namespace dr_nodectl
