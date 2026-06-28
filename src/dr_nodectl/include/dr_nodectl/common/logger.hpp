#ifndef DR_NODECTL_COMMON_LOGGER_HPP_
#define DR_NODECTL_COMMON_LOGGER_HPP_

#include <memory>
#include <string>

#include "log4cplus_dr/dr_logger.hpp"

namespace dr_nodectl {

class Logger {
public:
    static Logger& Instance();
    static void Initialize(const std::string& name = "dr_nodectl");

    template <typename... Args>
    void trace(const char* format, Args&&... args) {
        logger_->trace(format, std::forward<Args>(args)...);
    }

    template <typename... Args>
    void debug(const char* format, Args&&... args) {
        logger_->debug(format, std::forward<Args>(args)...);
    }

    template <typename... Args>
    void info(const char* format, Args&&... args) {
        logger_->info(format, std::forward<Args>(args)...);
    }

    template <typename... Args>
    void warn(const char* format, Args&&... args) {
        logger_->warn(format, std::forward<Args>(args)...);
    }

    template <typename... Args>
    void error(const char* format, Args&&... args) {
        logger_->error(format, std::forward<Args>(args)...);
    }

    template <typename... Args>
    void error(uint16_t error_code, const char* format, Args&&... args) {
        logger_->error(error_code, format, std::forward<Args>(args)...);
    }

    template <typename... Args>
    void fatal(const char* format, Args&&... args) {
        logger_->fatal(format, std::forward<Args>(args)...);
    }

private:
    Logger() = default;
    std::unique_ptr<DrLogger> logger_;
};

}  // namespace dr_nodectl

#endif  // DR_NODECTL_COMMON_LOGGER_HPP_
