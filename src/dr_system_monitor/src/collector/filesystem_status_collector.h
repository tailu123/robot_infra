#pragma once

#include <string>
#include <vector>

#include "system_types.h"

class FilesystemStatusCollector {
 public:
  FilesystemStatusCollector();

  /**
   * @brief Collects status for supported filesystems (ext4, vfat, f2fs)
   * @return FilesystemRaw containing info for each filesystem
   */
  FilesystemRaw collect() const;

 private:
  void parseSpaceUsage(FilesystemRaw& results) const;
  void parseInodeUsage(FilesystemRaw& results) const;
  void checkReadOnly(FilesystemRaw& results) const;

  std::string exec(const std::string& cmd) const;
};
