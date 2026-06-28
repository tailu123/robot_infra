# Process Status Monitoring Message
# Contains per-process CPU and memory usage information collected from Linux /proc filesystem

# Process State Definitions
# R - Running;  S - Sleeping;   D - Disk sleep (uninterruptible)    Z - Zombie; T - Stopped;    X - Dead;

# Lifecycle State Constants
uint8 LIFECYCLE_UNKNOWN = 0
uint8 LIFECYCLE_NEW     = 1
uint8 LIFECYCLE_ACTIVE  = 2
uint8 LIFECYCLE_DELETED = 3

# Timestamp and System Information
builtin_interfaces/Time timestamp       # Data collection timestamp
string soc_id                           # SoC identifier (e.g., "CPU_103", "CPU_104")

# Basic Process Information
int32 pid                               # Process ID
string cmd                              # Complete command line (from /proc/[pid]/cmdline)
                                    # Format: "/full/path/to/executable arg1 arg2 ..."
string state                            # Process state (R/S/D/Z/T/X)
uint8 lifecycle                         # Process lifecycle state

# Memory Usage Statistics (from /proc/[pid]/status)
uint64 rss_kb                           # Resident Set Size in KB (physical memory used)
uint64 vms_kb                           # Virtual Memory Size in KB
uint64 shm_kb                           # Shared Memory in KB (Shmem/RssShmem)
uint64 anon_kb                          # Anonymous memory in KB (RssAnon)

# CPU Usage Statistics (from /proc/[pid]/stat)
uint64 utime                            # User mode CPU time in clock ticks
uint64 stime                            # Kernel mode CPU time in clock ticks
float32 cpu_usage_pct                   # CPU usage percentage (0-100%)

# Process Timing Information
uint64 start_time_sec                   # Process start time (seconds since Unix epoch)

# Process Resource Counters
uint32 num_threads                      # Number of threads (/proc/[pid]/status Threads)
uint32 num_fds                          # Number of open file descriptors (count of /proc/[pid]/fd entries)

# I/O Statistics (from /proc/[pid]/io)
uint64 read_bytes                       # Actual bytes read
uint64 write_bytes                      # Actual bytes written

# Context Switch Statistics
uint64 ctx_vol                          # Voluntary context switches count
uint64 ctx_invol                        # Non-voluntary context switches count

# Page Fault Statistics (from /proc/[pid]/stat)
uint64 minflt                           # Minor page faults count (field 10)
uint64 majflt                           # Major page faults count (field 12)

