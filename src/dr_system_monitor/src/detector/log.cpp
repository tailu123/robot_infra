// log.cpp
#include "log.h"

#ifndef BUILD_TESTING

// 实现单例
CLog* CLog::getInstance() {
  static CLog instance;
  return &instance;
}

// 私有构造函数中初始化 DrLogger
CLog::CLog() {
  // 注意：DrLogger::initialize 应该在程序开始时调用一次
  logger_ = new DrLogger("");
}

// 析构函数
CLog::~CLog() { delete logger_; }

#endif

// 删除所有模板函数定义和显式实例化