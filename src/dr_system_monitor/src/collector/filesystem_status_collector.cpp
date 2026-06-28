#include "filesystem_status_collector.h"

#include <sys/statvfs.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <system_error>

FilesystemStatusCollector::FilesystemStatusCollector() {}

FilesystemRaw FilesystemStatusCollector::collect() const {
  FilesystemRaw results;
  parseSpaceUsage(results);
  parseInodeUsage(results);
  checkReadOnly(results);
  return results;
}

std::string FilesystemStatusCollector::exec(const std::string& cmd) const {
  char buffer[128];
  std::string result = "";
  FILE* pipe = popen(cmd.c_str(), "r");
  if (!pipe) {
    std::cerr << "[filesystem_status_collector] popen failed for command: " << cmd << std::endl;
    return "";
  }
  while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
    result += buffer;
  }
  int status = pclose(pipe);
  if (status == -1) {
    std::cerr << "[filesystem_status_collector] pclose failed for command: " << cmd << std::endl;
  }
  return result;
}

void FilesystemStatusCollector::parseSpaceUsage(FilesystemRaw& results) const {
  std::string cmd =
      "df -B1 -t ext4 -t vfat -t f2fs "
      "--output=source,target,fstype,size,used,avail 2>/dev/null";
  std::string output = exec(cmd);
  if (output.empty()) {
    return;
  }

  std::string line;
  std::stringstream ss(output);
  std::getline(ss, line);  // skip header

  FilesystemStatus fs;
  while (ss >> fs.device_path >> fs.mount_point >> fs.fs_type >> fs.total_bytes >> fs.used_bytes >>
         fs.available_bytes) {
    results.push_back(fs);
  }
}

void FilesystemStatusCollector::parseInodeUsage(FilesystemRaw& results) const {
  std::string cmd = "df -t ext4 -t f2fs --output=source,itotal,iused,iavail 2>/dev/null";
  std::string output = exec(cmd);
  if (output.empty()) {
    return;
  }

  std::string line, source;
  uint64_t total, used, free;

  std::stringstream ss(output);
  std::getline(ss, line);  // skip header
  while (ss >> source >> total >> used >> free) {
    for (auto& fs : results) {
      if (fs.device_path == source) {
        fs.used_inodes = used;
        fs.free_inodes = free;
        break;
      }
    }
  }

  // Reset vfat in one pass
  std::for_each(results.begin(), results.end(), [](auto& fs) {
    if (fs.fs_type == "vfat") {
      fs.used_inodes = fs.free_inodes = 0;
    }
  });
}

void FilesystemStatusCollector::checkReadOnly(FilesystemRaw& results) const {
  for (auto& fs : results) {
    struct statvfs vfs;
    if (statvfs(fs.mount_point.c_str(), &vfs) == 0) {
      // 检查 ST_RDONLY 标志
      fs.is_readonly = (vfs.f_flag & ST_RDONLY) != 0;
    } else {
      // 如果获取失败，默认设为 true 或 false？这里设为 true 更安全
      fs.is_readonly = true;
    }
  }
}