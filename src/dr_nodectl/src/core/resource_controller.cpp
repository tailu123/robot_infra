#include "dr_nodectl/core/resource_controller.hpp"

#include <array>
#include <cstdio>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <vector>

#include "dr_nodectl/common/logger.hpp"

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

std::vector<std::string> BuildProperties(const ResourceConfig& config) {
    std::vector<std::string> properties;
    if (config.cpu_quota_percent.has_value()) {
        properties.push_back("CPUQuota=" + std::to_string(*config.cpu_quota_percent) + "%");
    }
    if (config.cpu_weight.has_value()) {
        properties.push_back("CPUWeight=" + std::to_string(*config.cpu_weight));
    }
    if (config.allowed_cpus.has_value()) {
        properties.push_back("AllowedCPUs=" + *config.allowed_cpus);
    }
    if (config.memory_max.has_value()) {
        properties.push_back("MemoryMax=" + std::to_string(*config.memory_max));
    }
    if (config.memory_high.has_value()) {
        properties.push_back("MemoryHigh=" + std::to_string(*config.memory_high));
    }
    if (config.tasks_max.has_value()) {
        properties.push_back("TasksMax=" + std::to_string(*config.tasks_max));
    }
    if (config.nice.has_value()) {
        properties.push_back("Nice=" + std::to_string(*config.nice));
    }
    if (config.io_weight.has_value()) {
        properties.push_back("IOWeight=" + std::to_string(*config.io_weight));
    }
    return properties;
}

std::string JoinForLog(const std::vector<std::string>& properties) {
    std::ostringstream stream;
    for (size_t i = 0; i < properties.size(); ++i) {
        if (i > 0) {
            stream << ", ";
        }
        stream << properties[i];
    }
    return stream.str();
}

}  // namespace

OperationResult ResourceController::ApplyRuntimeLimits(const ModuleConfig& config) const {
    OperationResult result;
    result.success = true;
    result.error_code = ErrorCode::SUCCESS;

    if (!config.resource_config.HasAnyLimit()) {
        return result;
    }

    const std::vector<std::string> properties = BuildProperties(config.resource_config);
    if (properties.empty()) {
        return result;
    }

    Logger::Instance().info("[resource] Applying runtime cgroup limits for '%s': %s",
                            config.unit_name.c_str(),
                            JoinForLog(properties).c_str());

    std::string command = "systemctl set-property --runtime " + ShellEscape(config.unit_name);
    for (const auto& property : properties) {
        command += " " + ShellEscape(property);
    }
    command += " 2>&1";

    const auto command_result = RunCommand(command);
    if (command_result.exit_code == 0) {
        return result;
    }

    result.success = false;
    result.error_name = "systemctl set-property";
    result.error_message = Trim(command_result.output);
    if (IsPermissionDenied(result.error_message)) {
        result.error_code = ErrorCode::PERMISSION_DENIED;
    } else if (IsUnitNotFound(result.error_message)) {
        result.error_code = ErrorCode::UNIT_NOT_FOUND;
    } else {
        result.error_code = ErrorCode::RESOURCE_APPLY_FAILED;
    }

    Logger::Instance().error(result.error_code,
                             "[resource] Failed to apply cgroup limits for '%s' (exit=%d): %s",
                             config.unit_name.c_str(),
                             command_result.exit_code,
                             result.error_message.c_str());
    return result;
}

}  // namespace dr_nodectl
