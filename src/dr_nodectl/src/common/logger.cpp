#include "dr_nodectl/common/logger.hpp"

namespace dr_nodectl {

Logger& Logger::Instance() {
    static Logger instance;
    return instance;
}

void Logger::Initialize(const std::string& name) {
    auto& instance = Instance();
    DrLogger::initialize(name, "/var/opt/robot/log", "/var/opt/robot/conf/log.properties");
    instance.logger_ = std::make_unique<DrLogger>(name);
}

}  // namespace dr_nodectl
