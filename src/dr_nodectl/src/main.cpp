#include <iostream>
#include <string>

#include "dr_nodectl/common/logger.hpp"
#include "dr_nodectl/nodectl.hpp"

namespace {

void PrintUsage(const char* program_name) {
    std::cout << "Usage: " << program_name << " [options]\n"
              << "Options:\n"
              << "  --config <path>    Configuration file path\n"
              << "  --help             Show this help message\n";
}

}  // namespace

int main(int argc, char* argv[]) {
  std::string config_path = "/var/opt/robot/conf/dr_nodectl/dr_nodectl.yaml";
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--help" || arg == "-h") {
      PrintUsage(argv[0]);
      return 0;
    }
    if (arg == "--config" && i + 1 < argc) {
      config_path = argv[++i];
      continue;
    }
    std::cerr << "Unknown argument: " << arg << std::endl;
    PrintUsage(argv[0]);
    return 1;
  }

    try {
        dr_nodectl::Logger::Initialize("dr_nodectl");
        dr_nodectl::Logger::Instance().info("[daemon] dr_nodectl starting up...");

        dr_nodectl::NodeCtl nodectl;
        if (!nodectl.Init(config_path)) {
            dr_nodectl::Logger::Instance().fatal("Failed to initialize dr_nodectl");
            return 1;
        }

        nodectl.Run();
        dr_nodectl::Logger::Instance().info("[daemon] dr_nodectl exiting...");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }
}
