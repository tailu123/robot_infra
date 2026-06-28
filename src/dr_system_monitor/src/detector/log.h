// log.h
#ifndef CLOG_H
#define CLOG_H

#include <cstdint>
#include <cstdio>

#ifdef BUILD_TESTING

#define LOG_TRACE(fmt, ...) printf("[TRACE] " fmt "\n", ##__VA_ARGS__)
#define LOG_DEBUG(fmt, ...) printf("[DEBUG] " fmt "\n", ##__VA_ARGS__)
#define LOG_INFO(fmt, ...) printf("[INFO] " fmt "\n", ##__VA_ARGS__)
#define LOG_NOTICE(fmt, ...) printf("[NOTICE] " fmt "\n", ##__VA_ARGS__)
#define LOG_WARN(fmt, ...) printf("[WARN] " fmt "\n", ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) printf("[ERROR] " fmt "\n", ##__VA_ARGS__)
#define LOG_FATAL(fmt, ...) printf("[FATAL] " fmt "\n", ##__VA_ARGS__)

#else

#include "log4cplus_dr/dr_logger.hpp"

class CLog {
 public:
  static CLog* getInstance();

  // 删除拷贝构造函数和赋值操作符，确保单例唯一性
  CLog(const CLog&) = delete;
  CLog& operator=(const CLog&) = delete;

  // 日志方法包装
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
  void notice(const char* format, Args&&... args) {
    logger_->notice(format, std::forward<Args>(args)...);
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
  void fatal(const char* format, Args&&... args) {
    logger_->fatal(format, std::forward<Args>(args)...);
  }

 private:
  // 私有构造函数和析构函数
  CLog();
  ~CLog();

  DrLogger* logger_;
};

// 宏定义，方便调用日志方法
#define LOG_TRACE(...) CLog::getInstance()->trace(__VA_ARGS__)
#define LOG_DEBUG(...) CLog::getInstance()->debug(__VA_ARGS__)
#define LOG_INFO(...) CLog::getInstance()->info(__VA_ARGS__)
#define LOG_NOTICE(...) CLog::getInstance()->notice(__VA_ARGS__)
#define LOG_WARN(...) CLog::getInstance()->warn(__VA_ARGS__)
#define LOG_ERROR(...) CLog::getInstance()->error(__VA_ARGS__)
#define LOG_FATAL(...) CLog::getInstance()->fatal(__VA_ARGS__)

#endif

#endif  // CLOG_H