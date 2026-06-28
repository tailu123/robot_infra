# CPU故障检测器

<cite>
**本文引用的文件**
- [fault_detector_cpu.hpp](file://src/dr_system_monitor/src/detector/fault_detector_cpu.hpp)
- [fault_detector_cpu.cpp](file://src/dr_system_monitor/src/detector/fault_detector_cpu.cpp)
- [fault_detector.hpp](file://src/dr_system_monitor/src/detector/fault_detector.hpp)
- [fault_detector.cpp](file://src/dr_system_monitor/src/detector/fault_detector.cpp)
- [fault_detector_manager.hpp](file://src/dr_system_monitor/src/detector/fault_detector_manager.hpp)
- [fault_detector_manager.cpp](file://src/dr_system_monitor/src/detector/fault_detector_manager.cpp)
- [cpu_status_collector.h](file://src/dr_system_monitor/src/collector/cpu_status_collector.h)
- [cpu_status_collector.cpp](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp)
- [system_types.h](file://src/dr_system_monitor/src/system_types.h)
- [log.h](file://src/dr_system_monitor/src/detector/log.h)
- [log.cpp](file://src/dr_system_monitor/src/detector/log.cpp)
- [test_fault_detector_cpu.cpp](file://src/dr_system_monitor/test/test_fault_detector_cpu.cpp)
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
本技术文档围绕CPU故障检测器展开，系统性阐述FaultDetectorCpu类的实现原理与检测算法，涵盖CPU温度监控、使用率异常检测与频率异常检测三大能力。文档详细说明温度阈值设定、使用率检测逻辑、检测周期配置与告警触发机制；解释CPU状态数据的采集方式、处理流程与异常判断标准；并提供配置参数说明、性能优化建议与故障诊断方法。

## 项目结构
- CPU故障检测器位于dr_system_monitor模块的detector子目录，采用“检测器基类 + 具体检测器”的分层设计。
- CPU状态采集位于collector子目录，通过解析/proc与/sys设备树实现非阻塞、差分计算的利用率与温度、频率读取。
- 管理器统一注册与调度各类检测器，按Topic路由到对应检测器。

```mermaid
graph TB
subgraph "系统监控"
SM["system_monitor.cpp<br/>系统入口"]
MGR["FaultDetectorManager<br/>检测器管理器"]
DET_CPU["FaultDetectorCPU<br/>CPU故障检测器"]
COL["CpuStatusCollector<br/>CPU状态采集器"]
end
subgraph "数据模型"
TYPES["system_types.h<br/>CpuRaw/CpuUsageInfo等"]
MSG["drdds::msg::CPUStatus<br/>序列化消息"]
end
SM --> MGR
MGR --> DET_CPU
DET_CPU --> COL
COL --> TYPES
COL --> MSG
```

图表来源
- [fault_detector_manager.cpp:17-25](file://src/dr_system_monitor/src/detector/fault_detector_manager.cpp#L17-L25)
- [fault_detector_cpu.cpp:36-136](file://src/dr_system_monitor/src/detector/fault_detector_cpu.cpp#L36-L136)
- [cpu_status_collector.cpp:64-77](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L64-L77)
- [system_types.h:56-60](file://src/dr_system_monitor/src/system_types.h#L56-L60)

章节来源
- [fault_detector_manager.cpp:17-25](file://src/dr_system_monitor/src/detector/fault_detector_manager.cpp#L17-L25)
- [fault_detector_cpu.hpp:20-64](file://src/dr_system_monitor/src/detector/fault_detector_cpu.hpp#L20-L64)
- [cpu_status_collector.h:7-55](file://src/dr_system_monitor/src/collector/cpu_status_collector.h#L7-L55)

## 核心组件
- FaultDetectorCPU：继承自FaultDetector，实现CPU温度、使用率、频率的多指标阈值检测与事件生成。
- FaultDetector基类：提供统一配置、并发安全与多实例状态管理。
- CpuStatusCollector：非阻塞采集CPU利用率、温度、频率，支持差分计算与热传感器/频率路径自动探测。
- FaultDetectorManager：集中注册与路由检测器，按topic分发消息。
- system_types.h：定义CpuRaw/CpuUsageInfo/CpuTempsInfo/CpuFreqInfo等数据结构。
- 日志系统：log.h/log.cpp提供统一日志接口，支持测试模式下的printf输出。

章节来源
- [fault_detector_cpu.hpp:20-64](file://src/dr_system_monitor/src/detector/fault_detector_cpu.hpp#L20-L64)
- [fault_detector.hpp:35-63](file://src/dr_system_monitor/src/detector/fault_detector.hpp#L35-L63)
- [cpu_status_collector.h:7-55](file://src/dr_system_monitor/src/collector/cpu_status_collector.h#L7-L55)
- [system_types.h:26-60](file://src/dr_system_monitor/src/system_types.h#L26-L60)
- [log.h:22-72](file://src/dr_system_monitor/src/detector/log.h#L22-L72)

## 架构总览
CPU故障检测的整体流程如下：
- CpuStatusCollector周期性采集CPU状态，生成CpuRaw并映射为drdds::msg::CPUStatus。
- FaultDetectorManager根据topic路由到FaultDetectorCPU。
- FaultDetectorCPU对温度、使用率、频率分别提取最大值/最小值，结合配置阈值与LevelMonitor进行多级阈值判定，生成故障事件。

```mermaid
sequenceDiagram
participant COL as "CpuStatusCollector"
participant MAP as "系统状态映射器"
participant MGR as "FaultDetectorManager"
participant CPUDET as "FaultDetectorCPU"
participant MON as "LevelMonitor"
participant EVT as "FaultEvent"
COL->>MAP : 生成CPUStatus消息
MAP-->>MGR : 发布CPUStatus
MGR->>CPUDET : detect(CPUStatus)
CPUDET->>CPUDET : 提取温度/使用率/频率
CPUDET->>MON : 配置并检测阈值
MON-->>CPUDET : 返回故障类型与严重度
CPUDET-->>EVT : 组装事件并返回
MGR-->>COL : 输出事件
```

图表来源
- [fault_detector_manager.cpp:59-68](file://src/dr_system_monitor/src/detector/fault_detector_manager.cpp#L59-L68)
- [fault_detector_cpu.cpp:36-136](file://src/dr_system_monitor/src/detector/fault_detector_cpu.cpp#L36-L136)

## 详细组件分析

### FaultDetectorCPU类
- 职责：基于配置对CPU温度、使用率、频率进行阈值检测，生成故障事件。
- 关键点：
  - configure：筛选CPU相关故障码（温度、使用率、频率），调用基类配置。
  - detect：提取温度、使用率、频率，构建rawData，逐项调用LevelMonitor检测并组装事件。
  - isDataSame：历史遗留的去重逻辑已注释，当前采用直接覆盖策略。
  - calculateMinFrequencyRatio：计算最小频率使用率百分比，支持两种策略（基于最大频率与最小频率）。

```mermaid
classDiagram
class FaultDetector {
+configure(config, topic_name)
+detect(msg) vector~FaultEvent~
-topic_name_
-configs_map_
-mutex_
}
class FaultDetectorCPU {
+configure(config, topic_name)
+detect(msg) vector~FaultEvent~
-isDataSame(last, curr) bool
-calculateMinFrequencyRatio(cpu_data) uint32_t
-last_data_map_
-monitors_
}
FaultDetectorCPU --|> FaultDetector
```

图表来源
- [fault_detector.hpp:35-63](file://src/dr_system_monitor/src/detector/fault_detector.hpp#L35-L63)
- [fault_detector_cpu.hpp:20-64](file://src/dr_system_monitor/src/detector/fault_detector_cpu.hpp#L20-L64)

章节来源
- [fault_detector_cpu.cpp:23-136](file://src/dr_system_monitor/src/detector/fault_detector_cpu.cpp#L23-L136)
- [fault_detector_cpu.hpp:20-64](file://src/dr_system_monitor/src/detector/fault_detector_cpu.hpp#L20-L64)

### CPU状态采集器（CpuStatusCollector）
- 能力：
  - 利用率：解析/proc/stat，采用两次采样差分计算avg与各核利用率，避免阻塞。
  - 温度：自动探测/sys/class/thermal下的热区，读取温度并聚合为package_temp。
  - 频率：探测/sys/devices/system/cpu/cpuX/cpufreq路径，读取当前/最大/最小频率与Governor。
- 设计要点：
  - 首次采样返回全0，保证差分有效性。
  - 采样间隔小于100ms时跳过计算，避免噪声。
  - 路径探测失败时留空，由上层决定兜底策略。

```mermaid
flowchart TD
Start(["开始采集"]) --> ProcStat["读取/proc/stat<br/>解析总量与各核计数"]
ProcStat --> FirstSample{"首次采样？"}
FirstSample --> |是| SaveInit["保存初始样本<br/>返回全0利用率"]
FirstSample --> |否| DiffCalc["计算时间差与差分"]
DiffCalc --> Elapsed{"间隔<100ms？"}
Elapsed --> |是| Skip["跳过计算"]
Elapsed --> |否| Util["计算avg与各核利用率"]
Util --> Temp["探测/sys/class/thermal<br/>读取温度并聚合"]
Temp --> Freq["探测/cpufreq路径<br/>读取cur/max/min频率与Governor"]
Freq --> Out["返回CpuRaw"]
SaveInit --> Out
Skip --> Out
```

图表来源
- [cpu_status_collector.cpp:64-165](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L64-L165)
- [cpu_status_collector.cpp:167-202](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L167-L202)
- [cpu_status_collector.cpp:241-298](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L241-L298)

章节来源
- [cpu_status_collector.h:7-55](file://src/dr_system_monitor/src/collector/cpu_status_collector.h#L7-L55)
- [cpu_status_collector.cpp:64-327](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L64-L327)
- [system_types.h:26-60](file://src/dr_system_monitor/src/system_types.h#L26-L60)

### 故障检测算法与阈值策略
- 多指标提取：
  - 温度：取temps与package_temp的最大值作为当前温度。
  - 使用率：取util与avg_util的最大值作为当前使用率。
  - 频率：计算最小频率使用率百分比（基于当前频率与硬件最大频率）。
- 阈值判定：
  - 使用LevelMonitor进行多级阈值判定，支持“大于越坏/小于越坏”两类方向。
  - 支持迟滞（hysteresis）与确认次数（confirm_count）控制抖动与误报。
  - 严重度可为固定值或动态由阈值策略推导。
- 事件生成：
  - 每个故障码独立维护monitor，键为“resource_id:code”，实现多实例状态隔离。
  - 事件包含名称、代码、时间戳、资源列表、故障类型（开始/更新/停止）与严重度向量。

```mermaid
flowchart TD
In(["接收CPUStatus"]) --> Extract["提取温度/使用率/频率"]
Extract --> Build["构建rawData映射"]
Build --> Loop{"遍历配置项"}
Loop --> |存在| Monitor["查找或配置LevelMonitor"]
Monitor --> Detect["调用detect(current)"]
Detect --> HasEvt{"有事件？"}
HasEvt --> |是| Assemble["组装FaultEvent<br/>设置name/code/type/severities/resources"]
HasEvt --> |否| Next["下一个配置项"]
Assemble --> Next
Next --> Loop
Loop --> |完成| Return["返回事件列表"]
```

图表来源
- [fault_detector_cpu.cpp:87-135](file://src/dr_system_monitor/src/detector/fault_detector_cpu.cpp#L87-L135)

章节来源
- [fault_detector_cpu.cpp:36-136](file://src/dr_system_monitor/src/detector/fault_detector_cpu.cpp#L36-L136)
- [fault_detector.hpp:24-63](file://src/dr_system_monitor/src/detector/fault_detector.hpp#L24-L63)

### 配置参数与检测周期
- 配置项（FaultCfgItem）：
  - name：故障名称
  - code：故障码（CPU_TEMP_HIGH/CPU_USAGE_HIGH/CPU_FREQ_LOW）
  - severity：默认严重度（固定）
  - conditions：阈值条件列表（strategy=thresholds，direction=大于越坏/小于越坏，values为(严重度, 阈值)对，hysteresis迟滞，confirm_count确认次数）
- 检测周期：
  - 由上游采集与发布节奏决定；CPU采集器在100ms内重复采样会跳过计算，避免噪声。
  - LevelMonitor的确认次数与迟滞影响事件触发与恢复的稳定性。

章节来源
- [test_fault_detector_cpu.cpp:24-76](file://src/dr_system_monitor/test/test_fault_detector_cpu.cpp#L24-L76)
- [cpu_status_collector.cpp:127-135](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L127-L135)

### 告警触发机制
- 触发条件：当前值越过阈值且满足确认次数。
- 恢复条件：根据方向不同，小于等于恢复阈值（或大于等于恢复阈值）视为恢复。
- 事件类型：
  - START：新故障开始
  - UPDATE：严重度升级/降级
  - STOP：故障恢复
- 严重度：
  - 固定严重度：配置中指定
  - 动态严重度：由阈值策略推导（如多级阈值）

章节来源
- [test_fault_detector_cpu.cpp:112-176](file://src/dr_system_monitor/test/test_fault_detector_cpu.cpp#L112-L176)
- [test_fault_detector_cpu.cpp:181-240](file://src/dr_system_monitor/test/test_fault_detector_cpu.cpp#L181-L240)
- [test_fault_detector_cpu.cpp:422-462](file://src/dr_system_monitor/test/test_fault_detector_cpu.cpp#L422-L462)

## 依赖关系分析
- FaultDetectorManager统一注册CPU/Memory/Filesystem/Network检测器，并按topic分发消息。
- FaultDetectorCPU依赖LevelMonitor（阈值策略）与日志系统。
- CpuStatusCollector依赖system_types.h中的数据结构与系统文件接口。

```mermaid
graph LR
MGR["FaultDetectorManager"] --> CPUDET["FaultDetectorCPU"]
CPUDET --> BASE["FaultDetector"]
CPUDET --> LM["LevelMonitor"]
CPUDET --> LOG["日志系统"]
CPUDET --> COL["CpuStatusCollector"]
COL --> TYPES["system_types.h"]
```

图表来源
- [fault_detector_manager.cpp:17-25](file://src/dr_system_monitor/src/detector/fault_detector_manager.cpp#L17-L25)
- [fault_detector_cpu.cpp:13-16](file://src/dr_system_monitor/src/detector/fault_detector_cpu.cpp#L13-L16)

章节来源
- [fault_detector_manager.hpp:24-57](file://src/dr_system_monitor/src/detector/fault_detector_manager.hpp#L24-L57)
- [fault_detector_manager.cpp:17-68](file://src/dr_system_monitor/src/detector/fault_detector_manager.cpp#L17-L68)
- [fault_detector_cpu.hpp:12-14](file://src/dr_system_monitor/src/detector/fault_detector_cpu.hpp#L12-L14)

## 性能考虑
- 采集性能：
  - CpuStatusCollector采用两次采样差分计算，避免阻塞；100ms内重复采样跳过计算，降低噪声与开销。
  - 自动探测热区与频率路径，失败时留空，减少IO失败带来的延迟。
- 检测性能：
  - FaultDetectorCPU使用共享锁保护配置与状态，避免频繁加锁。
  - LevelMonitor按需配置，键为“resource_id:code”，避免跨实例干扰。
- 内存与日志：
  - 使用智能指针与局部变量，减少堆分配。
  - 日志在测试模式下使用printf，生产环境使用log4cplus，便于控制开销。

章节来源
- [cpu_status_collector.cpp:127-135](file://src/dr_system_monitor/src/collector/cpu_status_collector.cpp#L127-L135)
- [fault_detector_cpu.cpp:37-136](file://src/dr_system_monitor/src/detector/fault_detector_cpu.cpp#L37-L136)
- [log.h:22-72](file://src/dr_system_monitor/src/detector/log.h#L22-L72)

## 故障排查指南
- 常见问题与定位：
  - 无故障事件：检查CPUStatus的soc_id是否为空；确认配置中包含CPU相关故障码；查看日志中“data unchanged/skip”提示。
  - 频繁抖动：提高hysteresis或confirm_count；检查采集周期是否过短导致噪声。
  - 频率检测异常：确认/sys/devices/system/cpu/cpuX/cpufreq路径是否存在；检查cur/max/min频率读取是否成功。
  - 温度异常：确认/sys/class/thermal热区路径是否可读；检查package_temp聚合逻辑。
- 单元测试参考：
  - 温度/使用率的触发与恢复边界、多指标同时触发、空resource_id跳过等场景均有覆盖，可对照验证行为。

章节来源
- [test_fault_detector_cpu.cpp:281-350](file://src/dr_system_monitor/test/test_fault_detector_cpu.cpp#L281-L350)
- [test_fault_detector_cpu.cpp:739-757](file://src/dr_system_monitor/test/test_fault_detector_cpu.cpp#L739-L757)
- [fault_detector_cpu.cpp:41-51](file://src/dr_system_monitor/src/detector/fault_detector_cpu.cpp#L41-L51)

## 结论
FaultDetectorCPU通过“采集-映射-检测-事件”的流水线，实现了对CPU温度、使用率与频率的稳定检测。其基于LevelMonitor的多级阈值策略与迟滞/确认机制有效降低了误报与抖动风险。配合CpuStatusCollector的非阻塞差分采集与自动路径探测，整体具备良好的实时性与可维护性。建议在部署时结合实际硬件与业务负载调整阈值、迟滞与确认次数，并关注日志输出以辅助排障。

## 附录

### 数据模型与消息结构
- CpuRaw：包含温度、使用率、频率三类原始信息。
- CpuUsageInfo：avg与各核利用率。
- CpuTempsInfo：package_temp与各热区温度。
- CpuFreqInfo：各核当前/最大/最小频率与Governor。
- CPUStatus：序列化后的CPU状态消息，供检测器消费。

章节来源
- [system_types.h:26-60](file://src/dr_system_monitor/src/system_types.h#L26-L60)

### 关键流程图：频率使用率计算
```mermaid
flowchart TD
A["输入：cur_freq_khz, hw_max_freq_khz"] --> B{"两者大小一致？"}
B --> |是| C["逐核计算 ratio = cur/max * 100"]
C --> D["取最小ratio作为min_frequency"]
B --> |否| E{"存在hw_min_freq_khz？"}
E --> |是| F["取最小min_freq作为min_frequency"]
E --> |否| G["跳过频率检测"]
```

图表来源
- [fault_detector_cpu.cpp:149-173](file://src/dr_system_monitor/src/detector/fault_detector_cpu.cpp#L149-L173)