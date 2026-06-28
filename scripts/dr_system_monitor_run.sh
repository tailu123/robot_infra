#!/bin/bash
# dr_system_monitor CPU affinity wrapper
# Binds to CPU1-3 to avoid CPU0 (reserved for system IRQ handling)
exec taskset -c 1-3 /opt/robot/share/robot-infra/bin/dr_system_monitor "$@"
