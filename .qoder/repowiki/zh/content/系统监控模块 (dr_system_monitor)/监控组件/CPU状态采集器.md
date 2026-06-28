# CPU状态采集器

<cite>
**本文档引用的文件**
- [cpu_status_collector.h](file://src/dr_system_monitor/src/collector/cpu_status_collector.h)
- [cpu_status_collector.cpp](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp)
- [system_types.h](file://src/dr_system_monitor/src/system_types.h)
- [system_monitor.h](file://src/dr_system_monitor/src/system_monitor.h)
- [system_monitor.cpp](file://src/dr_system_monitor/src/system_monitor.cpp)
- [system_status_mapper.cpp](file://src/dr_system_monitor/src/mapper/system_status_mapper.cpp)
- [test_fault_detector_cpu.cpp](file://src/dr_system_monitor/test/test_fault_detector_cpu.cpp)
</cite>

## 目录
1. [简介](#简介)
2. [项目结构](#项目结构)
3. [核心组件](#核心组件)
4. [架构总览](#架构总览)
5. [详细组件分析](#详细组件分析)
6. [依赖关系分析](#依赖关系分析)
7. [性能考量](#性能考量)
8. [故障排查指南](#故障排查指南)
9. [结论](#结论)
10. [附录](#附录)

## 简介
本文件面向CPU状态采集器的使用者与维护者，系统性阐述CpuStatusCollector类的设计与实现，重点覆盖以下方面：
- 基于/proc/stat的CPU利用率统计算法（采用差分计算避免阻塞主循环）
- 温度传感器检测机制与热路径配置
- CPU频率路径发现与读取逻辑
- 核心计数器结构、热传感器路径配置、频率路径配置等关键数据结构
- 使用示例与最佳实践（首次采样的特殊处理、多核支持、时间戳管理、状态缓存机制）
- 扩展新温度传感器类型与频率监控方式的方法

## 项目结构
CPU状态采集器位于dr_system_monitor模块中，围绕CpuStatusCollector提供CPU利用率、温度与频率的三类指标采集，并通过SystemMonitor主循环按固定频率调度发布。

```mermaid
graph TB
SM["SystemMonitor<br/>主循环调度"] --> CS["CpuStatusCollector<br/>采集器"]
CS --> PS["/proc/stat<br/>利用率数据"]
CS --> TS["/sys/class/thermal/*<br/>温度传感器"]
CS --> CF["/sys/devices/system/cpu/*/cpufreq<br/>频率路径"]
CS --> MAP["SystemStatusMapper<br/>映射为消息"]
SM --> PUB["SystemStatusPublisher<br/>发布到DDS"]
SM --> FD["FaultDetectorManager<br/>故障检测"]
```

图表来源
- [system_monitor.cpp:203-229](file://src/dr_system_monitor/src/system_monitor.cpp#L203-L229)
- [cpu_status_collector.cpp:64-77](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L64-L77)
- [system_status_mapper.cpp:22-69](file://src/dr_system_monitor/src/mapper/system_status_mapper.cpp#L22-L69)

章节来源
- [system_monitor.cpp:147-317](file://src/dr_system_monitor/src/system_monitor.cpp#L147-L317)
- [cpu_status_collector.h:7-55](file://src/dr_system_monitor/src/collector/cpu_status_collector.h#L7-L55)

## 核心组件
- CpuStatusCollector：负责一次性采集CPU利用率、温度与频率，内部通过状态缓存与差分计算实现非阻塞的利用率统计。
- CpuCoreCounters：内核CPU计数器结构，用于存储用户态、内核态、空闲等计数，支撑利用率计算。
- CpuUsageInfo/CpuTempsInfo/CpuFreqInfo/CpuRaw：采集结果的数据结构，分别承载利用率、温度、频率与原始聚合数据。
- ThermalSensorPath/CpuFreqPath：热传感器与频率路径的配置结构，用于描述/sys下的具体路径。
- TimeStamp：统一的时间戳结构，提供纳秒级时间捕获能力。

章节来源
- [cpu_status_collector.h:34-55](file://src/dr_system_monitor/src/collector/cpu_status_collector.h#L34-L55)
- [system_types.h:11-60](file://src/dr_system_monitor/src/system_types.h#L11-L60)

## 架构总览
CpuStatusCollector在构造阶段探测核心数量、热传感器与频率路径；每次采集时：
1) 读取/proc/stat，计算当前总与各核计数
2) 首次采样记录状态但返回零利用率，后续采样进行差分计算
3) 读取温度传感器路径集合，汇总包温度与各核温度
4) 读取频率路径集合，填充当前/最大/最小频率与调节策略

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
-thermal_sensors_ vector<ThermalSensorPath>
-freq_paths_ vector<CpuFreqPath>
-last_total_ CpuCoreCounters
-last_cores_ vector<CpuCoreCounters>
-last_sample_time_ TimeStamp
-first_sample_ bool
}
class ThermalSensorPath {
+type string
+temp_path string
}
class CpuFreqPath {
+cur_freq_path string
+max_freq_path string
+min_freq_path string
+gov_path string
}
class CpuCoreCounters {
+user uint64_t
+nice uint64_t
+system uint64_t
+idle uint64_t
+iowait uint64_t
+irq uint64_t
+softirq uint64_t
+steal uint64_t
+guest uint64_t
+guest_nice uint64_t
}
class CpuUsageInfo {
+avg_util_pct double
+core_util_pct vector<double>
}
class CpuTempsInfo {
+package_temp double
+temps vector<double>
}
class CpuFreqInfo {
+cur_khz vector<uint32_t>
+max_khz vector<uint32_t>
+min_khz vector<uint32_t>
+gov_policy vector<string>
}
class CpuRaw {
+temps CpuTempsInfo
+usage CpuUsageInfo
+freqs CpuFreqInfo
}
CpuStatusCollector --> ThermalSensorPath : "使用"
CpuStatusCollector --> CpuFreqPath : "使用"
CpuStatusCollector --> CpuCoreCounters : "使用"
CpuStatusCollector --> CpuUsageInfo : "输出"
CpuStatusCollector --> CpuTempsInfo : "输出"
CpuStatusCollector --> CpuFreqInfo : "输出"
CpuRaw --> CpuTempsInfo : "包含"
CpuRaw --> CpuUsageInfo : "包含"
CpuRaw --> CpuFreqInfo : "包含"
```

图表来源
- [cpu_status_collector.h:7-55](file://src/dr_system_monitor/src/collector/cpu_status_collector.h#L7-L55)
- [system_types.h:26-60](file://src/dr_system_monitor/src/system_types.h#L26-L60)

## 详细组件分析

### CpuStatusCollector 设计与实现
- 构造阶段
  - 通过读取/proc/stat确定核心数，若失败默认为1
  - 自动探测热传感器路径集合（/sys/class/thermal/*）
  - 自动探测频率路径集合（/sys/devices/system/cpu/*/cpufreq）
- 采集流程
  - collect()一次性完成利用率、温度、频率采集
  - computeUsage()采用双采样+差分，避免阻塞主循环
  - 首次采样返回零利用率，后续采样根据时间间隔与计数差计算利用率
- 关键数据结构
  - CpuCoreCounters：累计计数，用于差分计算
  - CpuUsageInfo：平均利用率与各核利用率
  - CpuTempsInfo：包温度与各核温度
  - CpuFreqInfo：当前/最大/最小频率与调节策略
  - ThermalSensorPath/CpuFreqPath：路径配置结构

章节来源
- [cpu_status_collector.cpp:50-62](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L50-L62)
- [cpu_status_collector.cpp:64-77](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L64-L77)
- [cpu_status_collector.h:34-55](file://src/dr_system_monitor/src/collector/cpu_status_collector.h#L34-L55)

### 利用率统计算法（基于/proc/stat的差分计算）
- 输入来源：/proc/stat中的cpu与cpuN行
- 计算步骤
  - 读取当前总计数与各核计数
  - 首次采样：记录状态并返回零利用率
  - 后续采样：计算时间差（秒），若小于阈值则跳过
  - 总体利用率：1 - Δidle / Δtotal
  - 各核利用率：1 - Δidle_i / Δtotal_i
  - 更新状态缓存与时间戳

```mermaid
flowchart TD
Start(["进入 computeUsage"]) --> Read["读取当前 /proc/stat"]
Read --> First{"是否首次采样？"}
First --> |是| SaveFirst["保存当前状态<br/>更新时间戳"] --> ReturnZero["返回空利用率"] --> End(["结束"])
First --> |否| CalcDelta["计算时间差(秒)"]
CalcDelta --> Elapsed{"时间差 < 0.1s ?"}
Elapsed --> |是| ReturnZero
Elapsed --> |否| Diff["计算 total/idle 差分"]
Diff --> Valid{"差分 > 0 ?"}
Valid --> |否| ReturnZero
Valid --> |是| UtilAvg["计算总体利用率"]
UtilAvg --> Cores{"核心数匹配？"}
Cores --> |否| ReturnZero
Cores --> |是| UtilCores["计算各核利用率"]
UtilCores --> Update["更新 last_total_/last_cores_/last_sample_time_"]
Update --> Return["返回利用率结果"] --> End
```

图表来源
- [cpu_status_collector.cpp:108-165](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L108-L165)
- [cpu_status_collector.cpp:79-106](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L79-L106)

章节来源
- [cpu_status_collector.cpp:108-165](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L108-L165)
- [system_types.h:26-37](file://src/dr_system_monitor/src/system_types.h#L26-L37)

### 温度监控与传感器检测
- 传感器发现
  - 遍历/sys/class/thermal目录，筛选名称包含“thermal_zone”的条目
  - 读取type与temp文件，记录传感器类型与温度路径
- 读取与汇总
  - 逐个读取温度值（单位：毫摄氏度），转为摄氏度
  - 包温度：取所有读取到温度的平均值
  - 各核温度：直接使用读取到的温度列表

```mermaid
sequenceDiagram
participant Coll as "CpuStatusCollector"
participant FS as "文件系统"
Coll->>FS : "遍历 /sys/class/thermal/*"
FS-->>Coll : "返回 type/temp 路径"
Coll->>FS : "读取每个 temp 路径"
FS-->>Coll : "返回温度(毫摄氏度)"
Coll->>Coll : "转换为摄氏度并求平均"
Coll-->>Coll : "填充 CpuTempsInfo"
```

图表来源
- [cpu_status_collector.cpp:204-239](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L204-L239)
- [cpu_status_collector.cpp:167-202](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L167-L202)

章节来源
- [cpu_status_collector.cpp:204-239](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L204-L239)
- [cpu_status_collector.cpp:167-202](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L167-L202)

### 频率监控与路径发现
- 路径发现
  - 以核心数为核心上限，遍历/sys/devices/system/cpu/cpuX/cpufreq
  - 为每个有效CPU发现scaling_cur_freq、cpuinfo_max_freq、cpuinfo_min_freq、scaling_governor
- 读取与映射
  - 逐项读取数值或字符串，填充CpuFreqInfo
  - 当路径不存在时，对应字段保持默认值

```mermaid
sequenceDiagram
participant Coll as "CpuStatusCollector"
participant FS as "文件系统"
Coll->>Coll : "detectFreqPaths()"
loop 遍历 cpu0..cpuN
Coll->>FS : "检查 /sys/devices/system/cpu/cpuX/cpufreq 是否存在"
FS-->>Coll : "存在/不存在"
alt 存在
Coll->>FS : "读取 scaling_cur_freq"
FS-->>Coll : "数值(kHz)"
Coll->>FS : "读取 cpuinfo_max_freq"
FS-->>Coll : "数值(kHz)"
Coll->>FS : "读取 cpuinfo_min_freq"
FS-->>Coll : "数值(kHz)"
Coll->>FS : "读取 scaling_governor"
FS-->>Coll : "策略名"
Coll->>Coll : "填充 CpuFreqInfo"
end
end
Coll-->>Coll : "返回 CpuFreqInfo"
```

图表来源
- [cpu_status_collector.cpp:300-326](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L300-L326)
- [cpu_status_collector.cpp:241-298](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L241-L298)

章节来源
- [cpu_status_collector.cpp:300-326](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L300-L326)
- [cpu_status_collector.cpp:241-298](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L241-L298)

### 时间戳管理与状态缓存机制
- 时间戳
  - 使用TimeStamp::now()获取纳秒级时间
  - 在computeUsage()中计算两次采样之间的时间差，避免短周期内重复计算
- 状态缓存
  - last_total_/last_cores_保存上次采样计数
  - last_sample_time_保存上次采样时间
  - first_sample_控制首次采样行为

章节来源
- [system_types.h:11-22](file://src/dr_system_monitor/src/system_types.h#L11-L22)
- [cpu_status_collector.cpp:128-162](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L128-L162)

### 多核CPU支持与首次采样处理
- 多核支持
  - 通过读取/proc/stat中cpu与cpuN行，自动识别核心数量
  - 各核利用率独立计算，最终输出core_util_pct向量
- 首次采样
  - 首次采样仅保存状态，返回零利用率，避免因缺少历史数据导致的错误计算

章节来源
- [cpu_status_collector.cpp:50-62](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L50-L62)
- [cpu_status_collector.cpp:118-125](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L118-L125)

### 使用示例与最佳实践
- 在SystemMonitor主循环中按固定频率调用CpuStatusCollector::collect()
- 采集后通过SystemStatusMapper映射为CPUStatus消息并发布
- 故障检测器可基于CPUStatus中的包温度、平均利用率、频率等指标进行阈值判断

章节来源
- [system_monitor.cpp:203-229](file://src/dr_system_monitor/src/system_monitor.cpp#L203-L229)
- [system_status_mapper.cpp:22-69](file://src/dr_system_monitor/src/mapper/system_status_mapper.cpp#L22-L69)

### 扩展指南：新增温度传感器类型与频率监控方式
- 新增温度传感器类型
  - 在detectThermalSensors()中增加对特定type的识别与路径处理
  - 或在外部配置中指定传感器路径，再注入到thermal_sensors_中
- 新增频率监控方式
  - 在detectFreqPaths()中扩展路径发现逻辑（如支持其他命名空间）
  - 在readFreqs()中增加对新字段的读取与映射

章节来源
- [cpu_status_collector.cpp:204-239](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L204-L239)
- [cpu_status_collector.cpp:300-326](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L300-L326)

## 依赖关系分析
- CpuStatusCollector依赖
  - system_types.h：定义TimeStamp、CpuCoreCounters、CpuUsageInfo、CpuTempsInfo、CpuFreqInfo、CpuRaw等数据结构
  - /proc/stat：用于CPU利用率统计
  - /sys/class/thermal：用于温度传感器检测与读取
  - /sys/devices/system/cpu/*/cpufreq：用于频率路径发现与读取
- SystemMonitor集成
  - SystemMonitor::Impl持有CpuStatusCollector实例
  - 主循环按固定频率调用collect()并发布消息

```mermaid
graph LR
CS["CpuStatusCollector"] --> ST["system_types.h"]
CS --> PROC["/proc/stat"]
CS --> THERM["/sys/class/thermal/*"]
CS --> FREQ["/sys/devices/system/cpu/*/cpufreq"]
SM["SystemMonitor::Impl"] --> CS
SM --> MAP["SystemStatusMapper"]
SM --> PUB["SystemStatusPublisher"]
```

图表来源
- [cpu_status_collector.h:3-5](file://src/dr_system_monitor/src/collector/cpu_status_collector.h#L3-L5)
- [system_monitor.cpp:114-118](file://src/dr_system_monitor/src/system_monitor.cpp#L114-L118)

章节来源
- [cpu_status_collector.h:3-5](file://src/dr_system_monitor/src/collector/cpu_status_collector.h#L3-L5)
- [system_monitor.cpp:114-118](file://src/dr_system_monitor/src/system_monitor.cpp#L114-L118)

## 性能考量
- 非阻塞设计：利用双采样+差分计算，避免长时间IO阻塞
- 时间窗口控制：短周期内跳过计算，降低抖动
- 路径发现优化：以核心数为上限，减少无效IO
- 字符串解析：使用高效解析接口，避免额外内存分配

## 故障排查指南
- 无法读取/proc/stat
  - 检查权限与内核版本
  - 观察返回值与错误日志
- 温度读取为空
  - 确认/sys/class/thermal路径是否存在
  - 检查type与temp文件可读性
- 频率读取为空
  - 确认cpufreq子目录存在
  - 检查scaling_cur_freq等文件是否存在且可读
- 首次采样利用率异常
  - 首次采样返回零为预期行为
  - 确认至少两次采样间隔大于阈值

章节来源
- [cpu_status_collector.cpp:79-106](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L79-L106)
- [cpu_status_collector.cpp:167-202](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L167-L202)
- [cpu_status_collector.cpp:241-298](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L241-L298)

## 结论
CpuStatusCollector通过简洁而稳健的设计实现了CPU利用率、温度与频率的高效采集。其基于/proc/stat的差分计算确保了非阻塞与稳定，配合热/频路径的自动发现与读取，满足多平台与多核环境的需求。结合SystemMonitor的主循环调度与SystemStatusMapper的消息映射，形成完整的系统监控闭环。

## 附录
- 关键数据结构定义参考：[system_types.h:11-60](file://src/dr_system_monitor/src/system_types.h#L11-L60)
- 采集器类声明参考：[cpu_status_collector.h:7-55](file://src/dr_system_monitor/src/collector/cpu_status_collector.h#L7-L55)
- 采集器实现参考：[cpu_status_collector.cpp:1-327](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L1-L327)
- 主循环调度参考：[system_monitor.cpp:147-317](file://src/dr_system_monitor/src/system_monitor.cpp#L147-317)
- 消息映射参考：[system_status_mapper.cpp:22-69](file://src/dr_system_monitor/src/mapper/system_status_mapper.cpp#L22-69)
- 单元测试参考（故障检测）：[test_fault_detector_cpu.cpp:1-817](file://src/dr_system_monitor/test/test_fault_detector_cpu.cpp#L1-L817)