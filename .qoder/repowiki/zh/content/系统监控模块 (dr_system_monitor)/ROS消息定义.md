# ROS消息定义

<cite>
**本文引用的文件**
- [ProcessStatus.msg](file://src/dr_system_monitor/msg/ProcessStatus.msg)
- [process_status_collector.h](file://src/dr_system_monitor/src/collector/process_status_collector.h)
- [process_status_collector.cpp](file://src/dr_system_monitor/src/collector/process_status_collector.cpp)
- [system_types.h](file://src/dr_system_monitor/src/system_types.h)
- [system_status_mapper.h](file://src/dr_system_monitor/src/mapper/system_status_mapper.h)
- [system_status_mapper.cpp](file://src/dr_system_monitor/src/mapper/system_status_mapper.cpp)
- [system_status_publisher.h](file://src/dr_system_monitor/src/publisher/system_status_publisher.h)
- [system_status_publisher.cpp](file://src/dr_system_monitor/src/publisher/system_status_publisher.cpp)
- [system_monitor.cpp](file://src/dr_system_monitor/src/system_monitor.cpp)
- [test_process_status_collector.cpp](file://src/dr_system_monitor/test/test_process_status_collector.cpp)
- [CMakeLists.txt](file://src/dr_system_monitor/CMakeLists.txt)
</cite>

## 目录
1. [简介](#简介)
2. [项目结构](#项目结构)
3. [核心组件](#核心组件)
4. [架构总览](#架构总览)
5. [详细组件分析](#详细组件分析)
6. [依赖分析](#依赖分析)
7. [性能考虑](#性能考虑)
8. [故障排查指南](#故障排查指南)
9. [结论](#结论)
10. [附录](#附录)

## 简介
本文件面向dr_system_monitor的ROS消息定义，聚焦ProcessStatus消息的数据结构设计与使用流程。文档从消息字段定义出发，解释字段间的关系与约束，给出采集、映射、发布与订阅的完整链路，并提供实际使用示例、版本兼容性与扩展指导。

## 项目结构
dr_system_monitor模块采用“采集-映射-发布-打印”的分层设计，ProcessStatus作为系统状态消息族的一员，承载单个进程的资源使用与生命周期信息，通过DrDDS通道进行传输。

```mermaid
graph TB
subgraph "dr_system_monitor"
A["采集层<br/>ProcessStatusCollector"]
B["映射层<br/>SystemStatusMapper"]
C["发布层<br/>SystemStatusPublisher"]
D["打印层<br/>SystemStatusPrinter"]
E["系统监控主循环<br/>SystemMonitor::run"]
end
subgraph "DrDDS通道"
CH_CPU["/cpu_status"]
CH_MEM["/memory_status"]
CH_NET["/network_status"]
CH_FS["/filesystem_status"]
CH_PROC["/process_status"]
end
A --> B --> C --> CH_PROC
E --> A
E --> B
E --> C
E --> D
```

**图表来源**
- [system_monitor.cpp:147-318](file://src/dr_system_monitor/src/system_monitor.cpp#L147-L318)
- [system_status_publisher.cpp:9-50](file://src/dr_system_monitor/src/publisher/system_status_publisher.cpp#L9-L50)
- [system_status_mapper.cpp:135-168](file://src/dr_system_monitor/src/mapper/system_status_mapper.cpp#L135-L168)

**章节来源**
- [CMakeLists.txt:10-68](file://src/dr_system_monitor/CMakeLists.txt#L10-L68)
- [system_monitor.cpp:147-318](file://src/dr_system_monitor/src/system_monitor.cpp#L147-L318)

## 核心组件
- ProcessStatus消息：描述单个进程的资源使用、状态与生命周期等信息，供DrDDS通道传输。
- ProcessStatusCollector：从/proc文件系统采集进程数据，计算CPU使用率、增量指标，维护生命周期与异常检测。
- SystemStatusMapper：将ProcessRaw映射为ProcessStatus消息序列。
- SystemStatusPublisher：初始化DrDDS通道并发布ProcessStatus消息。
- SystemMonitor：主循环调度各采集器与发布器，按频率控制发布节奏。

**章节来源**
- [ProcessStatus.msg:1-54](file://src/dr_system_monitor/msg/ProcessStatus.msg#L1-L54)
- [process_status_collector.h:18-147](file://src/dr_system_monitor/src/collector/process_status_collector.h#L18-L147)
- [system_status_mapper.h:9-27](file://src/dr_system_monitor/src/mapper/system_status_mapper.h#L9-L27)
- [system_status_publisher.h:8-33](file://src/dr_system_monitor/src/publisher/system_status_publisher.h#L8-L33)
- [system_monitor.cpp:147-318](file://src/dr_system_monitor/src/system_monitor.cpp#L147-L318)

## 架构总览
ProcessStatus消息在系统中的流转路径如下：

```mermaid
sequenceDiagram
participant SM as "SystemMonitor"
participant PC as "ProcessStatusCollector"
participant MAP as "SystemStatusMapper"
participant PUB as "SystemStatusPublisher"
participant DDS as "DrDDS通道(/process_status)"
SM->>PC : collectFiltered()
PC-->>SM : ProcessRaw(含生命周期/增量指标)
SM->>MAP : mapProcess(res_id, ts, ProcessRaw)
MAP-->>SM : vector<ProcessStatus>
SM->>PUB : pubProcesses(vector<ProcessStatus>)
PUB->>DDS : Write(ProcessStatus)
Note over DDS : 订阅方接收ProcessStatus消息
```

**图表来源**
- [system_monitor.cpp:231-239](file://src/dr_system_monitor/src/system_monitor.cpp#L231-L239)
- [system_status_mapper.cpp:135-168](file://src/dr_system_monitor/src/mapper/system_status_mapper.cpp#L135-L168)
- [system_status_publisher.cpp:43-49](file://src/dr_system_monitor/src/publisher/system_status_publisher.cpp#L43-L49)

## 详细组件分析

### ProcessStatus消息字段定义与语义
ProcessStatus消息字段分为以下几类：
- 时间戳与系统标识：timestamp、soc_id
- 基本进程信息：pid、cmd、state、lifecycle
- 内存使用：rss_kb、vms_kb、shm_kb、anon_kb
- CPU使用：utime、stime、cpu_usage_pct
- 进程时间信息：start_time_sec
- 资源计数器：num_threads、num_fds
- I/O统计：read_bytes、write_bytes
- 上下文切换：ctx_vol、ctx_invol
- 页面错误：minflt、majflt

字段关系与约束：
- 生命周期(lifecycle)：由采集器根据PID历史与命令行变化判定NEW/ACTIVE/DELETED；与state字段相互独立。
- CPU使用率(cpu_usage_pct)：基于两次采样的utime+stime差值与时间间隔计算，受ticks_per_second影响。
- start_time_sec：由/proc/[pid]/stat的starttime结合系统开机时间换算得到。
- 增量指标(delta_*字段)：仅用于内部异常检测，不参与序列化。

**章节来源**
- [ProcessStatus.msg:13-54](file://src/dr_system_monitor/msg/ProcessStatus.msg#L13-L54)
- [system_types.h:138-178](file://src/dr_system_monitor/src/system_types.h#L138-L178)

### 采集器：ProcessStatusCollector
职责与算法要点：
- 全量采集：遍历/proc目录，读取每个PID的/cmdline、/status、/stat、/io、/fd，构建ProcessInfo。
- CPU使用率计算：维护上次(utime+stime, 时间戳)，当前样本若满足最小采样间隔，则计算百分比。
- 生命周期跟踪：维护PID->命令行的历史映射，区分NEW与ACTIVE；对消失的PID生成DELETED快照。
- 增量异常检测：计算minflt/majflt/ctx_vol/ctx_invol的增量，结合阈值判断异常。
- TopN筛选：分别按CPU与内存排序取前N，合并去重，形成最终结果。

```mermaid
flowchart TD
Start(["开始采集"]) --> ListPIDs["枚举/proc下的PID"]
ListPIDs --> ReadProc["读取/cmdline,/status,/stat,/io,/fd"]
ReadProc --> CalcCPU["计算CPU使用率(差分)"]
CalcCPU --> Delta["计算增量指标(minflt/majflt/ctx)"]
Delta --> Lifecycle["更新生命周期(NEW/ACTIVE/DELETED)"]
Lifecycle --> Split["分离NEW/DELETED/ZOMBIE与ACTIVE"]
Split --> FilterActive["ACTIVE按CPU/内存TopN筛选"]
FilterActive --> Merge["合并去重并限制总数"]
Merge --> End(["返回ProcessRaw"])
```

**图表来源**
- [process_status_collector.cpp:42-80](file://src/dr_system_monitor/src/collector/process_status_collector.cpp#L42-L80)
- [process_status_collector.cpp:507-626](file://src/dr_system_monitor/src/collector/process_status_collector.cpp#L507-L626)

**章节来源**
- [process_status_collector.h:18-147](file://src/dr_system_monitor/src/collector/process_status_collector.h#L18-L147)
- [process_status_collector.cpp:160-209](file://src/dr_system_monitor/src/collector/process_status_collector.cpp#L160-L209)
- [process_status_collector.cpp:507-626](file://src/dr_system_monitor/src/collector/process_status_collector.cpp#L507-L626)

### 映射器：SystemStatusMapper
将ProcessRaw映射为ProcessStatus序列，完成字段赋值与类型转换（如cpu_usage_pct的float转换），并注入timestamp与soc_id。

**章节来源**
- [system_status_mapper.h:9-27](file://src/dr_system_monitor/src/mapper/system_status_mapper.h#L9-L27)
- [system_status_mapper.cpp:135-168](file://src/dr_system_monitor/src/mapper/system_status_mapper.cpp#L135-L168)

### 发布器：SystemStatusPublisher
初始化DrDDS通道并发布ProcessStatus消息，支持批量发布。

**章节来源**
- [system_status_publisher.h:8-33](file://src/dr_system_monitor/src/publisher/system_status_publisher.h#L8-L33)
- [system_status_publisher.cpp:9-50](file://src/dr_system_monitor/src/publisher/system_status_publisher.cpp#L9-L50)

### 主循环：SystemMonitor::run
按频率控制采集与发布，其中进程状态以5秒间隔发布一次。

**章节来源**
- [system_monitor.cpp:231-239](file://src/dr_system_monitor/src/system_monitor.cpp#L231-L239)

### 单元测试：异常检测与TopN策略
测试覆盖了增量异常检测、去重合并、内核线程行为、分类顺序与上限控制等逻辑，确保消息质量与稳定性。

**章节来源**
- [test_process_status_collector.cpp:75-516](file://src/dr_system_monitor/test/test_process_status_collector.cpp#L75-L516)

## 依赖分析
- 消息定义依赖DrDDS公共类型，映射与发布均基于drdds::msg命名空间。
- 采集器依赖Linux /proc文件系统接口，涉及多处系统调用与文件IO。
- 发布器依赖DrDDS通道初始化，通道名为"/process_status"。

```mermaid
graph LR
MSG["ProcessStatus.msg"] --> MAP["SystemStatusMapper"]
COL["ProcessStatusCollector"] --> MAP
MAP --> PUB["SystemStatusPublisher"]
PUB --> DDS["DrDDS通道(/process_status)"]
MON["SystemMonitor::run"] --> COL
MON --> MAP
MON --> PUB
```

**图表来源**
- [system_status_mapper.cpp:135-168](file://src/dr_system_monitor/src/mapper/system_status_mapper.cpp#L135-L168)
- [system_status_publisher.cpp:9-50](file://src/dr_system_monitor/src/publisher/system_status_publisher.cpp#L9-L50)
- [system_monitor.cpp:231-239](file://src/dr_system_monitor/src/system_monitor.cpp#L231-L239)

**章节来源**
- [system_status_mapper.cpp:135-168](file://src/dr_system_monitor/src/mapper/system_status_mapper.cpp#L135-L168)
- [system_status_publisher.cpp:9-50](file://src/dr_system_monitor/src/publisher/system_status_publisher.cpp#L9-L50)
- [system_monitor.cpp:231-239](file://src/dr_system_monitor/src/system_monitor.cpp#L231-L239)

## 性能考虑
- 采集频率：进程状态默认5秒一次，兼顾实时性与系统开销。
- 差分计算：CPU使用率依赖两次采样，需保证采样间隔≥100ms以避免无效计算。
- 增量指标：使用delta值避免长时间运行导致的累计值误报。
- TopN限制：合并后限制总数，降低消息体积与下游处理压力。
- I/O优化：/proc文件系统访问频繁，建议在容器或受限环境下谨慎评估可用性。

[本节为通用性能讨论，无需列出具体文件来源]

## 故障排查指南
- 无数据输出：确认/proc文件系统可读且采集器成功枚举PID；检查DrDDS通道初始化是否成功。
- CPU使用率为0：检查ticks_per_second与采样间隔，确认至少有一次有效差分计算。
- 生命周期异常：核对lifecycle_history_缓存与PID复用场景，确保NEW/ACTIVE判定逻辑正确。
- 增量检测误报：调整DEFAULT_DELTA_*阈值，或在上层业务中增加去抖动策略。
- 发布失败：检查SystemStatusPublisher::init返回值与通道句柄有效性。

**章节来源**
- [system_monitor.cpp:162-173](file://src/dr_system_monitor/src/system_monitor.cpp#L162-L173)
- [process_status_collector.cpp:193-203](file://src/dr_system_monitor/src/collector/process_status_collector.cpp#L193-L203)
- [system_status_publisher.cpp:9-17](file://src/dr_system_monitor/src/publisher/system_status_publisher.cpp#L9-L17)

## 结论
ProcessStatus消息以简洁明确的字段组织进程状态，配合采集器的差分与增量策略，能够在保证准确性的同时降低系统负担。通过映射与发布器的解耦设计，消息可在DrDDS通道稳定传输，满足系统监控与故障检测需求。

[本节为总结性内容，无需列出具体文件来源]

## 附录

### 字段关系与约束图
```mermaid
classDiagram
class ProcessInfo {
+int pid
+string cmd
+string state
+uint8 lifecycle
+uint64 rss_kb
+uint64 vms_kb
+uint64 shm_kb
+uint64 anon_kb
+uint64 utime
+uint64 stime
+double cpu_usage_pct
+uint64 start_time_sec
+uint32 num_threads
+uint32 num_fds
+uint32 processor
+uint64 read_bytes
+uint64 write_bytes
+uint64 ctx_vol
+uint64 ctx_invol
+uint64 minflt
+uint64 majflt
+uint64 delta_minflt
+uint64 delta_majflt
+uint64 delta_ctx_vol
+uint64 delta_ctx_invol
}
class ProcessStatus {
+builtin_interfaces/Time timestamp
+string soc_id
+int32 pid
+string cmd
+string state
+uint8 lifecycle
+uint64 rss_kb
+uint64 vms_kb
+uint64 shm_kb
+uint64 anon_kb
+uint64 utime
+uint64 stime
+float32 cpu_usage_pct
+uint64 start_time_sec
+uint32 num_threads
+uint32 num_fds
+uint64 read_bytes
+uint64 write_bytes
+uint64 ctx_vol
+uint64 ctx_invol
+uint64 minflt
+uint64 majflt
}
ProcessInfo <.. ProcessStatus : "映射"
```

**图表来源**
- [system_types.h:146-178](file://src/dr_system_monitor/src/system_types.h#L146-L178)
- [system_status_mapper.cpp:135-168](file://src/dr_system_monitor/src/mapper/system_status_mapper.cpp#L135-L168)

### 消息使用示例（步骤说明）
- 创建采集器实例并执行采集：参考[process_status_collector.h:22-41](file://src/dr_system_monitor/src/collector/process_status_collector.h#L22-L41)与[process_status_collector.cpp:42-80](file://src/dr_system_monitor/src/collector/process_status_collector.cpp#L42-L80)。
- 执行过滤与生命周期标注：参考[process_status_collector.cpp:507-626](file://src/dr_system_monitor/src/collector/process_status_collector.cpp#L507-L626)。
- 映射为ProcessStatus消息：参考[system_status_mapper.cpp:135-168](file://src/dr_system_monitor/src/mapper/system_status_mapper.cpp#L135-L168)。
- 初始化发布器并发布：参考[system_status_publisher.cpp:9-17](file://src/dr_system_monitor/src/publisher/system_status_publisher.cpp#L9-L17)与[system_status_publisher.cpp:43-49](file://src/dr_system_monitor/src/publisher/system_status_publisher.cpp#L43-L49)。
- 订阅模式：订阅DrDDS通道"/process_status"以接收ProcessStatus消息。

**章节来源**
- [process_status_collector.h:22-41](file://src/dr_system_monitor/src/collector/process_status_collector.h#L22-L41)
- [process_status_collector.cpp:507-626](file://src/dr_system_monitor/src/collector/process_status_collector.cpp#L507-L626)
- [system_status_mapper.cpp:135-168](file://src/dr_system_monitor/src/mapper/system_status_mapper.cpp#L135-L168)
- [system_status_publisher.cpp:9-17](file://src/dr_system_monitor/src/publisher/system_status_publisher.cpp#L9-L17)
- [system_status_publisher.cpp:43-49](file://src/dr_system_monitor/src/publisher/system_status_publisher.cpp#L43-L49)

### 版本兼容性与扩展指导
- 字段兼容性：新增字段建议保持向后兼容，避免破坏现有订阅者解析。
- 序列化规则：遵循DrDDS消息序列化约定，确保跨节点一致。
- 扩展建议：如需扩展字段，应在消息定义中声明并在映射器中显式赋值；同时更新发布器与订阅端适配逻辑。
- 阈值与策略：异常检测阈值可通过配置或运行时参数调整，避免硬编码带来的维护成本。

[本节为通用指导，无需列出具体文件来源]