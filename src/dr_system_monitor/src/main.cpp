#include <cstdlib>

#include "system_monitor.h"

int main(int argc, char* argv[]) {
  SystemMonitor monitor;
  return monitor.run(argc, argv) ? EXIT_SUCCESS : EXIT_FAILURE;
}
