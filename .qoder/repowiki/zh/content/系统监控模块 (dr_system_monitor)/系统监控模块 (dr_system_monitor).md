# 系统监控模块 (dr_system_monitor)

<cite>
**本文引用的文件**
- [src/dr_system_monitor/src/main.cpp](file://src/dr_system_monitor/src/main.cpp)
- [src/dr_system_monitor/src/system_monitor.h](file://src/dr_system_monitor/src/system_monitor.h)
- [src/dr_system_monitor/src/system_monitor.cpp](file://src/dr_system_monitor/src/system_monitor.cpp)
- [src/dr_system_monitor/src/system_types.h](file://src/dr_system_monitor/src/system_types.h)
- [src/dr_system_monitor/msg/ProcessStatus.msg](file://src/dr_system_monitor/msg/ProcessStatus.msg)
- [src/dr_system_monitor/src/collector/cpu_status_collector.h](file://src/dr_system_monitor/src/collector/cpu_status_collector.h)
- [src/dr_system_monitor/src/collector/memory_status_collector.h](file://src/dr_system_monitor/src/collector/memory_status_collector.h)
- [src/dr_system_monitor/src/collector/network_status_collector.h](file://src/dr_system_monitor/src/collector/network_status_collector.h)
- [src/dr_system_monitor/src/collector/filesystem_status_collector.h](file://src/dr_system_monitor/src/collector/filesystem_status_collector.h)
- [src/dr_system_monitor/src/collector/process_status_collector.h](file://src/dr_system_monitor/src/collector/process_status_collector.h)
- [src/dr_system_monitor/src/detector/fault_detector_manager.hpp](file://src/dr_system_monitor/src/detector/fault_detector_manager.hpp)
- [src/dr_system_monitor/src/detector/fault_detector_cpu.hpp](file://src/dr_system_monitor/src/detector/fault_detector_cpu.hpp)
- [src/dr_system_monitor/src/detector/fault_detector_memory.hpp](file://src/dr_system_monitor/src/detector/fault_detector_memory.hpp)
- [src/dr_system_monitor/src/detector/fault_detector_network.hpp](file://src/dr_system_monitor/src/detector/fault_detector_network.hpp)
- [src/dr_system_monitor/src/detector/fault_detector_filesystem.hpp](file://src/dr_system_monitor/src/detector/fault_detector_filesystem.hpp)
- [src/dr_system_monitor/src/detector/log.h](file://src/dr_system_monitor/src/detector/log.h)
- [src/dr_system_monitor/src/mapper/system_status_mapper.h](file://src/dr_system_monitor/src/mapper/system_status_mapper.h)
- [src/dr_system_monitor/src/publisher/system_status_publisher.h](file://src/dr_system_monitor/src/publisher/system_status_publisher.h)
- [src/dr_system_monitor/src/printer/system_status_printer.h](file://src/dr_system_monitor/src/printer/system_status_printer.h)
- [conf/log.properties](file://conf/log.properties)
</cite>

## 目录
1. [简介](#简介)
2. [项目结构](#项目结构)
3. [核心组件](#核心组件)
4. [架构总览](#架构总览)
5. [详细组件分析](#详细组件分析)
6. [依赖关系分析](#依赖关系分析)
7. [性能考虑](#性能考虑)
8. [故障排查指南](#故障排查指南)
9. [结论](#结论)
10. [附录](#附录)

## 简介
dr_system_monitor 是一个面向嵌入式与机器人平台的系统级监控模块，负责对 CPU、内存、网络、文件系统以及进程状态进行周期性采集，并通过故障检测系统识别潜在问题，最终将标准化后的状态数据通过 DDS 发布，同时提供控制台可视化输出与日志记录能力。该模块采用分层架构：采集层、映射层、检测层、发布层与打印层，配合统一的时间戳与资源标识，确保跨组件的数据一致性与可追溯性。

## 项目结构
模块位于 src/dr_system_monitor 目录，主要由以下层次构成：
- 入口与运行时：main.cpp、system_monitor.{h,cpp}
- 数据类型与常量：system_types.h
- ROS 消息定义：msg/ProcessStatus.msg
- 采集器：collector 下的各组件头文件
- 故障检测器：detector 下的管理器与专用检测器头文件
- 映射器：mapper/system_status_mapper.h
- 发布器：publisher/system_status_publisher.h
- 打印器：printer/system_status_printer.h
- 日志配置：conf/log.properties

```mermaid
graph TB
A["入口 main.cpp<br/>启动 SystemMonitor"] --> B["SystemMonitor 类<br/>封装运行时与组件生命周期"]
B --> C["采集器集合<br/>CPU/Memory/Network/Filesystem/Process"]
B --> D["映射器<br/>SystemStatusMapper"]
B --> E["故障检测器管理器<br/>FaultDetectorManager"]
B --> F["发布器<br/>SystemStatusPublisher"]
B --> G["打印器<br/>SystemStatusPrinter"]
B --> H["日志初始化<br/>DrLogger + log.properties"]
B --> I["DDS 初始化<br/>DrDDSManager::Init"]
```

图表来源
- [src/dr_system_monitor/src/main.cpp:1-9](file://src/dr_system_monitor/src/main.cpp#L1-L9)
- [src/dr_system_monitor/src/system_monitor.cpp:147-317](file://src/dr_system_monitor/src/system_monitor.cpp#L147-L317)

章节来源
- [src/dr_system_monitor/src/main.cpp:1-9](file://src/dr_system_monitor/src/main.cpp#L1-L9)
- [src/dr_system_monitor/src/system_monitor.h:1-34](file://src/dr_system_monitor/src/system_monitor.h#L1-L34)
- [src/dr_system_monitor/src/system_monitor.cpp:147-317](file://src/dr_system_monitor/src/system_monitor.cpp#L147-L317)

## 核心组件
- SystemMonitor：对外唯一入口，负责组件初始化、主循环调度、信号处理、日志与 DDS 初始化、故障客户端构造、发布器初始化、故障检测器管理器初始化与配置、按频率采集与发布。
- 采集器：分别从 /proc、/sys、/proc/[pid] 等路径读取系统与进程状态，生成原始数据结构。
- 映射器：将原始采集数据映射为 DDS 消息类型，统一字段与命名。
- 故障检测器管理器：集中管理各类专用检测器，接收映射后的消息，触发事件并上报。
- 发布器：通过 DDS 发布系统状态消息。
- 打印器：将消息格式化为人类可读文本，用于控制台输出。
- 日志：基于 DrLogger 与 log.properties 进行日志输出与级别控制。

章节来源
- [src/dr_system_monitor/src/system_monitor.cpp:107-137](file://src/dr_system_monitor/src/system_monitor.cpp#L107-L137)
- [src/dr_system_monitor/src/system_monitor.cpp:147-317](file://src/dr_system_monitor/src/system_monitor.cpp#L147-L317)

## 架构总览
系统监控模块采用“采集-映射-检测-发布-打印”的流水线式架构，主循环按不同频率驱动各采集器，映射为 DDS 消息后进入故障检测环节，检测到异常则记录日志并发布故障事件，同时根据需要输出进程快照；最后通过发布器将消息推送到 DDS 总线，打印器输出人类可读信息。

```mermaid
sequenceDiagram
participant SM as "SystemMonitor"
participant CPU as "CpuStatusCollector"
participant MAP as "SystemStatusMapper"
participant DET as "FaultDetectorManager"
participant PUB as "SystemStatusPublisher"
participant PRN as "SystemStatusPrinter"
participant LOG as "DrLogger"
SM->>CPU : "collect()"
CPU-->>SM : "CpuRaw"
SM->>MAP : "mapCpu(res_id, ts, CpuRaw)"
MAP-->>SM : "CPUStatus"
SM->>DET : "detect('/cpu_status', CPUStatus)"
DET-->>SM : "FaultEvent[]"
alt "有 START 事件"
SM->>PRN : "dumpProcessesByCore(cpu_msg, processes)"
PRN-->>LOG : "warn 输出"
end
SM->>PRN : "format(cpu_msg)"
PRN-->>LOG : "info 输出"
SM->>PUB : "pubCpu(cpu_msg)"
```

图表来源
- [src/dr_system_monitor/src/system_monitor.cpp:203-229](file://src/dr_system_monitor/src/system_monitor.cpp#L203-L229)
- [src/dr_system_monitor/src/system_monitor.cpp:210-217](file://src/dr_system_monitor/src/system_monitor.cpp#L210-L217)

## 详细组件分析

### 数据模型与消息定义
- 时间戳：TimeStamp 提供从系统时钟获取当前时间的能力，支持秒与纳秒字段。
- CPU：CpuRaw 包含温度、使用率与频率信息；CpuUsageInfo/CpuTempsInfo/CpuFreqInfo 为具体字段载体。
- 内存：MemoryRaw 即 MemoryStatus，包含总内存、可用内存、缓冲与缓存、交换分区等。
- 网络：NetworkRaw 为接口列表，包含接口名、收发字节、丢包、错误计数与吞吐量等。
- 文件系统：FilesystemRaw 为挂载点列表，包含设备路径、文件系统类型、总空间、已用空间、可用空间、inode 使用情况与只读标记。
- 进程：ProcessRaw 为进程列表，包含 PID、命令行、状态、生命周期、RSS/VMS/共享匿名内存、CPU 时间、开始时间、线程数、FD 数、I/O 字节、上下文切换、缺页次数等；并提供增量字段用于异常检测。
- ROS 消息：ProcessStatus.msg 定义了单个进程的监控字段，包括生命周期状态、内存统计、CPU 统计、时间信息、资源计数、I/O 统计、上下文切换与缺页统计等。

章节来源
- [src/dr_system_monitor/src/system_types.h:11-178](file://src/dr_system_monitor/src/system_types.h#L11-L178)
- [src/dr_system_monitor/msg/ProcessStatus.msg:1-54](file://src/dr_system_monitor/msg/ProcessStatus.msg#L1-L54)

### CPU 状态采集器
- 功能要点
  - 通过解析 /proc/stat 计算整体与每核的 CPU 利用率，采用差分方式避免阻塞。
  - 读取温度传感器路径，支持多路热传感器探测与温度读取。
  - 读取 CPU 频率信息（当前、最大、最小）与调节策略，支持路径探测。
  - 首次采样返回零利用率，后续采样基于上次样本差分计算。
- 关键实现模式
  - 内部维护上次采样总量与每核计数器、采样时间，首次采样标记。
  - 利用 readProcStat/readTemps/readFreqs 分别读取三类数据源。
  - computeUsage 基于差分计算平均与每核利用率。

```mermaid
classDiagram
class CpuStatusCollector {
+collect() CpuRaw
-readProcStat(total, cores) bool
-computeUsage() CpuUsageInfo
-readTemps() CpuTempsInfo
-detectThermalSensors() void
-readFreqs() CpuFreqInfo
-detectFreqPaths() void
-core_count_ size_t
-thermal_sensors_ vector<Tree>
-freq_paths_ vector<Tree>
-last_total_ CpuCoreCounters
-last_cores_ vector<CpuCoreCounters>
-last_sample_time_ TimeStamp
-first_sample_ bool
}
```

图表来源
- [src/dr_system_monitor/src/collector/cpu_status_collector.h:7-56](file://src/dr_system_monitor/src/collector/cpu_status_collector.h#L7-L56)

章节来源
- [src/dr_system_monitor/src/collector/cpu_status_collector.h:7-56](file://src/dr_system_monitor/src/collector/cpu_status_collector.h#L7-L56)

### 内存状态采集器
- 功能要点
  - 从 /proc/meminfo 读取内存统计，填充 MemoryStatus 结构。
  - 提供 collect 接口一次性返回当前内存状态。
- 复杂度与性能
  - 单次 IO 读取，O(1) 时间复杂度，开销极低。

```mermaid
classDiagram
class MemoryStatusCollector {
+collect() MemoryRaw
-readMeminfo() MemoryStatus
}
```

图表来源
- [src/dr_system_monitor/src/collector/memory_status_collector.h:9-27](file://src/dr_system_monitor/src/collector/memory_status_collector.h#L9-L27)

章节来源
- [src/dr_system_monitor/src/collector/memory_status_collector.h:9-27](file://src/dr_system_monitor/src/collector/memory_status_collector.h#L9-L27)

### 网络状态采集器
- 功能要点
  - 从 /proc/net/dev 读取各网络接口的收发字节与丢包、错误计数。
  - 通过最近两次采样的差分计算吞吐量（bytes/sec）。
  - 维护每个接口的上次采样时间与累计字节数，实现非阻塞差分。
- 复杂度与性能
  - 单次 IO 读取与哈希表查表，O(N)（N 为接口数），开销低。

```mermaid
classDiagram
class NetworkStatusCollector {
+collect() NetworkRaw
-parseNetDev(results) void
-checkLinkStatus(results) void
-calculateThroughput(results) void
-last_samples_ map<string, InterfaceSample>
}
class InterfaceSample {
+timestamp steady_clock
+tx_bytes uint64
+rx_bytes uint64
}
```

图表来源
- [src/dr_system_monitor/src/collector/network_status_collector.h:10-33](file://src/dr_system_monitor/src/collector/network_status_collector.h#L10-L33)

章节来源
- [src/dr_system_monitor/src/collector/network_status_collector.h:10-33](file://src/dr_system_monitor/src/collector/network_status_collector.h#L10-L33)

### 文件系统状态采集器
- 功能要点
  - 支持 ext4、vfat、f2fs 等常见文件系统，遍历挂载点并统计空间与 inode 使用情况。
  - 通过系统命令与 /proc/mounts 解析挂载信息，检查只读标记。
- 复杂度与性能
  - IO 与命令执行开销受挂载点数量影响，O(M)（M 为挂载点数）。

```mermaid
classDiagram
class FilesystemStatusCollector {
+collect() FilesystemRaw
-parseSpaceUsage(results) void
-parseInodeUsage(results) void
-checkReadOnly(results) void
-exec(cmd) string
}
```

图表来源
- [src/dr_system_monitor/src/collector/filesystem_status_collector.h:8-25](file://src/dr_system_monitor/src/collector/filesystem_status_collector.h#L8-L25)

章节来源
- [src/dr_system_monitor/src/collector/filesystem_status_collector.h:8-25](file://src/dr_system_monitor/src/collector/filesystem_status_collector.h#L8-L25)

### 进程状态采集器
- 功能要点
  - 从 /proc/[pid]/stat、/proc/[pid]/status、/proc/[pid]/io、/proc/[pid]/fd 等路径读取进程信息。
  - 支持过滤：按 CPU 与内存使用 TopN 合并去重，标记生命周期（NEW/ACTIVE/DELETED）。
  - 提供全量采集与过滤采集两种接口。
  - 内置异常检测：基于 FD、线程数、内存、缺页、上下文切换等阈值判断异常进程。
- 关键实现模式
  - 维护上次全量快照与上次累计值，用于增量计算与生命周期判定。
  - readStatData/readStatusData/readIoData/countFileDescriptors 等分职责读取。
  - filterNormalProcesses/mergeResults/detectAnomalies 实现过滤与合并策略。

```mermaid
classDiagram
class ProcessStatusCollector {
+collect() ProcessRaw
+collectFiltered(top_n_limit) ProcessRaw
-readProcessInfo(pid) ProcessInfo
-readIoData(pid, info) void
-countFileDescriptors(pid) uint32_t
-readCmdlineData(pid) string
-readCommData(pid) string
-readStatusData(pid, info) void
-readStatData(pid, info) void
-isDigits(name) bool
-isAnomalous(proc) bool
-detectAnomalies(processes) ProcessRaw
-filterNormalProcesses(processes, top_n_limit) ProcessRaw
-mergeResults(anomalies, normals, max_total) ProcessRaw
-last_process_cpu_time_ map<int, pair>
-lifecycle_history_ map<int, pair>
-last_full_snapshot_ vector<ProcessInfo>
-last_accumulated_values_ map<int, tuple>
}
```

图表来源
- [src/dr_system_monitor/src/collector/process_status_collector.h:18-147](file://src/dr_system_monitor/src/collector/process_status_collector.h#L18-L147)

章节来源
- [src/dr_system_monitor/src/collector/process_status_collector.h:18-147](file://src/dr_system_monitor/src/collector/process_status_collector.h#L18-L147)

### 故障检测系统
- 故障检测器管理器
  - 负责初始化与配置，接收映射后的消息，按路径路由到对应专用检测器。
  - 在检测到 START 事件时，可联动输出进程快照（CPU/内存维度）。
- 专用检测器
  - CPU 检测器：基于 CPU 使用率、温度、频率等阈值触发。
  - 内存检测器：基于可用内存、缓存/缓冲变化等阈值触发。
  - 网络检测器：基于接口状态、吞吐量、丢包/错误计数等阈值触发。
  - 文件系统检测器：基于空间/inode 使用率、只读状态等阈值触发。
- 日志与事件
  - 使用 DrLogger 输出事件摘要，区分 START/END 等类型。
  - 通过 FaultClient 将事件发布到 DDS。

```mermaid
classDiagram
class FaultDetectorManager {
+init() void
+configure(configs) void
+detect(path, msg) vector<FaultEvent>
}
class FaultDetectorCPU
class FaultDetectorMemory
class FaultDetectorNetwork
class FaultDetectorFilesystem
FaultDetectorManager --> FaultDetectorCPU : "路由到"
FaultDetectorManager --> FaultDetectorMemory : "路由到"
FaultDetectorManager --> FaultDetectorNetwork : "路由到"
FaultDetectorManager --> FaultDetectorFilesystem : "路由到"
```

图表来源
- [src/dr_system_monitor/src/detector/fault_detector_manager.hpp](file://src/dr_system_monitor/src/detector/fault_detector_manager.hpp)
- [src/dr_system_monitor/src/detector/fault_detector_cpu.hpp](file://src/dr_system_monitor/src/detector/fault_detector_cpu.hpp)
- [src/dr_system_monitor/src/detector/fault_detector_memory.hpp](file://src/dr_system_monitor/src/detector/fault_detector_memory.hpp)
- [src/dr_system_monitor/src/detector/fault_detector_network.hpp](file://src/dr_system_monitor/src/detector/fault_detector_network.hpp)
- [src/dr_system_monitor/src/detector/fault_detector_filesystem.hpp](file://src/dr_system_monitor/src/detector/fault_detector_filesystem.hpp)

章节来源
- [src/dr_system_monitor/src/system_monitor.cpp:175-179](file://src/dr_system_monitor/src/system_monitor.cpp#L175-L179)
- [src/dr_system_monitor/src/system_monitor.cpp:209-217](file://src/dr_system_monitor/src/system_monitor.cpp#L209-L217)
- [src/dr_system_monitor/src/system_monitor.cpp:247-263](file://src/dr_system_monitor/src/system_monitor.cpp#L247-L263)
- [src/dr_system_monitor/src/system_monitor.cpp:274-284](file://src/dr_system_monitor/src/system_monitor.cpp#L274-L284)
- [src/dr_system_monitor/src/system_monitor.cpp:295-305](file://src/dr_system_monitor/src/system_monitor.cpp#L295-L305)

### 数据映射与发布
- 映射器
  - 将 CpuRaw/MemoryRaw/NetworkRaw/FilesystemRaw/ProcessRaw 映射为对应的 DDS 消息类型，填充资源标识、时间戳等公共字段。
- 发布器
  - 初始化时绑定资源标识，随后按类别发布 CPU、进程、内存、网络、文件系统消息。
- 打印器
  - 将消息格式化为人类可读文本，输出到 DrLogger，便于运维查看。

```mermaid
flowchart TD
A["采集器输出 Raw"] --> B["SystemStatusMapper 映射"]
B --> C["SystemStatusPublisher 发布"]
B --> D["SystemStatusPrinter 格式化输出"]
C --> E["DDS 总线"]
D --> F["DrLogger 控制台/文件"]
```

图表来源
- [src/dr_system_monitor/src/system_monitor.cpp:207-227](file://src/dr_system_monitor/src/system_monitor.cpp#L207-L227)
- [src/dr_system_monitor/src/system_monitor.cpp:235-237](file://src/dr_system_monitor/src/system_monitor.cpp#L235-L237)
- [src/dr_system_monitor/src/system_monitor.cpp:245-266](file://src/dr_system_monitor/src/system_monitor.cpp#L245-L266)
- [src/dr_system_monitor/src/system_monitor.cpp:273-287](file://src/dr_system_monitor/src/system_monitor.cpp#L273-L287)
- [src/dr_system_monitor/src/system_monitor.cpp:294-309](file://src/dr_system_monitor/src/system_monitor.cpp#L294-L309)

章节来源
- [src/dr_system_monitor/src/system_monitor.cpp:169-173](file://src/dr_system_monitor/src/system_monitor.cpp#L169-L173)
- [src/dr_system_monitor/src/system_monitor.cpp:207-227](file://src/dr_system_monitor/src/system_monitor.cpp#L207-L227)
- [src/dr_system_monitor/src/system_monitor.cpp:235-237](file://src/dr_system_monitor/src/system_monitor.cpp#L235-L237)
- [src/dr_system_monitor/src/system_monitor.cpp:245-266](file://src/dr_system_monitor/src/system_monitor.cpp#L245-L266)
- [src/dr_system_monitor/src/system_monitor.cpp:273-287](file://src/dr_system_monitor/src/system_monitor.cpp#L273-L287)
- [src/dr_system_monitor/src/system_monitor.cpp:294-309](file://src/dr_system_monitor/src/system_monitor.cpp#L294-L309)

### 主循环与调度
- 信号处理：捕获 SIGINT/SIGTERM/SIGTSTP，设置退出标志，优雅停机。
- 日志初始化：DrLogger::initialize，加载 conf/log.properties。
- DDS 初始化：DrDDSManager::Init，绑定网卡接口。
- 发布器初始化：publisher.init(res_id)。
- 故障检测器管理器：fault_detector_manager.init() 与 configure(all_config)。
- 主循环：按频率采集、映射、检测、打印、发布，每轮休眠 1 秒。

```mermaid
flowchart TD
Start(["启动"]) --> Sig["注册信号处理器"]
Sig --> LogInit["初始化 DrLogger"]
LogInit --> DDS["初始化 DrDDSManager"]
DDS --> PubInit["初始化 Publisher"]
PubInit --> DetInit["初始化 FaultDetectorManager 并配置"]
DetInit --> Loop{"running 且未收到停止信号"}
Loop --> |是| Tick["now = get_now_s()"]
Tick --> CPU["CPU 采样 & 映射 & 检测 & 打印 & 发布"]
Tick --> Proc["Process 采样 & 映射 & 打印 & 发布"]
Tick --> Mem["Memory 采样 & 映射 & 检测 & 打印 & 发布"]
Tick --> Net["Network 采样 & 映射 & 检测 & 打印 & 发布"]
Tick --> FS["Filesystem 采样 & 映射 & 检测 & 打印 & 发布"]
CPU --> Sleep["sleep(1s)"]
Proc --> Sleep
Mem --> Sleep
Net --> Sleep
FS --> Sleep
Sleep --> Loop
Loop --> |否| Exit(["退出"])
```

图表来源
- [src/dr_system_monitor/src/system_monitor.cpp:151-156](file://src/dr_system_monitor/src/system_monitor.cpp#L151-L156)
- [src/dr_system_monitor/src/system_monitor.cpp:157-164](file://src/dr_system_monitor/src/system_monitor.cpp#L157-L164)
- [src/dr_system_monitor/src/system_monitor.cpp:169-179](file://src/dr_system_monitor/src/system_monitor.cpp#L169-L179)
- [src/dr_system_monitor/src/system_monitor.cpp:194-313](file://src/dr_system_monitor/src/system_monitor.cpp#L194-L313)

章节来源
- [src/dr_system_monitor/src/system_monitor.cpp:151-156](file://src/dr_system_monitor/src/system_monitor.cpp#L151-L156)
- [src/dr_system_monitor/src/system_monitor.cpp:157-164](file://src/dr_system_monitor/src/system_monitor.cpp#L157-L164)
- [src/dr_system_monitor/src/system_monitor.cpp:169-179](file://src/dr_system_monitor/src/system_monitor.cpp#L169-L179)
- [src/dr_system_monitor/src/system_monitor.cpp:194-313](file://src/dr_system_monitor/src/system_monitor.cpp#L194-L313)

## 依赖关系分析
- 组件耦合
  - SystemMonitor 对采集器、映射器、检测器、发布器、打印器存在直接依赖，但通过头文件声明与实现分离降低耦合。
  - 采集器之间相互独立，仅依赖 system_types.h 中的通用数据结构。
  - 检测器通过 FaultDetectorManager 路由，避免与发布器直接耦合。
- 外部依赖
  - DrLogger：日志框架。
  - DrDDSManager：DDS 通信初始化。
  - FaultClient：故障事件发布客户端。
  - Linux /proc 与 /sys 文件系统：采集数据来源。

```mermaid
graph LR
SM["SystemMonitor"] --> COL["采集器集合"]
SM --> MAP["SystemStatusMapper"]
SM --> DET["FaultDetectorManager"]
SM --> PUB["SystemStatusPublisher"]
SM --> PRN["SystemStatusPrinter"]
SM --> DDS["DrDDSManager"]
SM --> LOG["DrLogger"]
DET --> FC["FaultClient"]
COL --> TYPES["system_types.h"]
```

图表来源
- [src/dr_system_monitor/src/system_monitor.cpp:24-35](file://src/dr_system_monitor/src/system_monitor.cpp#L24-L35)
- [src/dr_system_monitor/src/system_monitor.cpp:163-167](file://src/dr_system_monitor/src/system_monitor.cpp#L163-L167)

章节来源
- [src/dr_system_monitor/src/system_monitor.cpp:24-35](file://src/dr_system_monitor/src/system_monitor.cpp#L24-L35)
- [src/dr_system_monitor/src/system_monitor.cpp:163-167](file://src/dr_system_monitor/src/system_monitor.cpp#L163-L167)

## 性能考虑
- 采样频率
  - CPU：1Hz，最高频率，保证实时性。
  - Process：5Hz，兼顾可观测性与开销。
  - Memory/Network：10Hz，平衡更新频率与 IO。
  - Filesystem：200s，最低频率，减少频繁 IO。
- 非阻塞差分
  - CPU/网络/进程均采用上次样本差分计算，避免重复打开文件与昂贵操作。
- 过滤与合并
  - 进程采集默认 TopN 合并，限制输出规模，降低 DDS 压力与下游处理成本。
- 日志与打印
  - 仅在检测到 START 事件或必要时输出进程快照，避免冗余日志。
- 线程与休眠
  - 主循环每轮 sleep(1s)，保证 CPU 占用低，适合长期运行。

## 故障排查指南
- 无法初始化 DDS
  - 检查 DrDDSManager::Init 的网卡参数是否正确，确认 eth0/eth1 是否存在。
  - 章节来源: [src/dr_system_monitor/src/system_monitor.cpp:163-164](file://src/dr_system_monitor/src/system_monitor.cpp#L163-L164)
- 发布器初始化失败
  - 检查 publisher.init(res_id) 返回值，确认资源标识与权限。
  - 章节来源: [src/dr_system_monitor/src/system_monitor.cpp:170-173](file://src/dr_system_monitor/src/system_monitor.cpp#L170-L173)
- 无数据输出
  - 检查采集器是否成功读取 /proc 与 /sys，确认权限与内核版本兼容。
  - 章节来源: [src/dr_system_monitor/src/collector/cpu_status_collector.h:11-16](file://src/dr_system_monitor/src/collector/cpu_status_collector.h#L11-L16)
- 故障事件未上报
  - 检查 FaultDetectorManager 是否已 init/configure，确认 FaultClient 可通信。
  - 章节来源: [src/dr_system_monitor/src/system_monitor.cpp:175-179](file://src/dr_system_monitor/src/system_monitor.cpp#L175-L179)
- 日志级别与输出位置
  - 检查 conf/log.properties 与 DrLogger::initialize 参数。
  - 章节来源: [src/dr_system_monitor/src/system_monitor.cpp:157-159](file://src/dr_system_monitor/src/system_monitor.cpp#L157-L159), [conf/log.properties](file://conf/log.properties)

## 结论
dr_system_monitor 通过清晰的分层架构与合理的采样策略，实现了对系统关键指标的稳定采集与发布，并结合故障检测与可视化输出，满足机器人平台对系统可观测性的需求。其模块化设计便于扩展新的采集器与检测器，同时通过频率控制与过滤机制保障性能与资源占用。

## 附录
- 使用示例（概念性说明）
  - 启动节点：通过 systemd 或脚本启动 system_monitor。
  - 查看日志：关注 DrLogger 输出，特别是 START 事件与进程快照。
  - 监控 DDS 主题：订阅 CPU、Memory、Network、FileSystem、ProcessStatus 等主题。
- 扩展建议
  - 新增采集器：遵循 system_types.h 的数据结构，实现 collect 接口并在 SystemMonitor 中接入。
  - 新增检测器：在 FaultDetectorManager 中注册路由，并实现 detect 方法。
  - 性能优化：根据硬件能力调整采样频率，优化 TopN 合并与差分计算。