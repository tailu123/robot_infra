# 节点控制模块 (dr_nodectl)

<cite>
**本文引用的文件**
- [README.md](file://src/dr_nodectl/README.md)
- [CMakeLists.txt](file://src/dr_nodectl/CMakeLists.txt)
- [dr_nodectl.yaml](file://src/dr_nodectl/config/dr_nodectl.yaml)
- [dr_nodectl_run.sh](file://scripts/dr_nodectl_run.sh)
- [nodectl.hpp](file://src/dr_nodectl/include/dr_nodectl/nodectl.hpp)
- [nodectl.cpp](file://src/dr_nodectl/src/nodectl.cpp)
- [module_manager.hpp](file://src/dr_nodectl/include/dr_nodectl/core/module_manager.hpp)
- [module_entry.hpp](file://src/dr_nodectl/include/dr_nodectl/core/module_entry.hpp)
- [dds_publisher.hpp](file://src/dr_nodectl/include/dr_nodectl/dds/dds_publisher.hpp)
- [dds_subscriber.hpp](file://src/dr_nodectl/include/dr_nodectl/dds/dds_subscriber.hpp)
- [systemd_gateway.hpp](file://src/dr_nodectl/include/dr_nodectl/systemd/systemd_gateway.hpp)
- [config.hpp](file://src/dr_nodectl/include/dr_nodectl/common/config.hpp)
- [types.hpp](file://src/dr_nodectl/include/dr_nodectl/common/types.hpp)
- [main.cpp](file://src/dr_nodectl/src/main.cpp)
- [dr_nodectl.service.in](file://src/dr_nodectl/systemd/dr_nodectl.service.in)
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
dr_nodectl 是一个面向机器人平台的节点控制与编排工具，支持多操作系统类型（如 CC1、CD1 等）。其主要能力包括：开机自启动、启动/停止/重启服务、查看服务状态与日志、查看服务配置等。该模块通过 systemd 管理各子服务单元，并借助 DDS 进行命令下发与状态上报；同时内置健康巡检与审计机制，确保系统在复杂网络与资源环境下稳定运行。

本技术文档围绕以下主题展开：设计理念、核心功能、架构设计、NodeCtl 主控制器工作原理、模块管理器的注册与生命周期管理、DDS 通信实现细节、systemd 网关的服务控制与状态监控、配置文件详解与使用示例、故障处理与性能优化建议，以及扩展开发最佳实践。

章节来源
- [README.md:1-14](file://src/dr_nodectl/README.md#L1-L14)

## 项目结构
dr_nodectl 的源码采用按功能域分层组织的方式，核心目录与职责如下：
- include/dr_nodectl：对外公开的头文件，按领域划分为 common、core、dds、systemd 四个子目录，分别提供通用类型、核心编排、DDS 通信、systemd 网关等接口定义。
- src：实现代码，对应 include 下的各领域模块，入口为 main.cpp。
- config：默认配置文件 dr_nodectl.yaml。
- systemd：systemd 服务模板 dr_nodectl.service.in。
- scripts：运行脚本 dr_nodectl_run.sh，用于设置 CPU 亲和性。
- CMakeLists.txt：构建配置，包含依赖查找、安装规则、打包参数等。

```mermaid
graph TB
A["可执行程序<br/>dr_nodectl"] --> B["入口<br/>main.cpp"]
B --> C["主控制器<br/>nodectl.hpp/.cpp"]
C --> D["模块管理器<br/>module_manager.hpp"]
C --> E["命令队列<br/>command_queue.hpp"]
C --> F["systemd 网关<br/>systemd_gateway.hpp"]
C --> G["DDS 订阅者<br/>dds_subscriber.hpp"]
C --> H["DDS 发布者<br/>dds_publisher.hpp"]
D --> I["模块条目<br/>module_entry.hpp"]
D --> J["资源控制器<br/>resource_controller.hpp"]
C --> K["配置加载<br/>config.hpp"]
C --> L["通用类型/错误码<br/>types.hpp"]
```

图表来源
- [main.cpp:18-52](file://src/dr_nodectl/src/main.cpp#L18-L52)
- [nodectl.hpp:18-47](file://src/dr_nodectl/include/dr_nodectl/nodectl.hpp#L18-L47)
- [nodectl.cpp:26-99](file://src/dr_nodectl/src/nodectl.cpp#L26-L99)
- [module_manager.hpp:17-58](file://src/dr_nodectl/include/dr_nodectl/core/module_manager.hpp#L17-L58)
- [module_entry.hpp:14-57](file://src/dr_nodectl/include/dr_nodectl/core/module_entry.hpp#L14-L57)
- [systemd_gateway.hpp:17-52](file://src/dr_nodectl/include/dr_nodectl/systemd/systemd_gateway.hpp#L17-L52)
- [dds_subscriber.hpp:15-34](file://src/dr_nodectl/include/dr_nodectl/dds/dds_subscriber.hpp#L15-L34)
- [dds_publisher.hpp:14-28](file://src/dr_nodectl/include/dr_nodectl/dds/dds_publisher.hpp#L14-L28)
- [config.hpp:26-58](file://src/dr_nodectl/include/dr_nodectl/common/config.hpp#L26-L58)
- [types.hpp:9-112](file://src/dr_nodectl/include/dr_nodectl/common/types.hpp#L9-L112)

章节来源
- [CMakeLists.txt:43-51](file://src/dr_nodectl/CMakeLists.txt#L43-L51)
- [CMakeLists.txt:65-80](file://src/dr_nodectl/CMakeLists.txt#L65-L80)
- [dr_nodectl.service.in:1-20](file://src/dr_nodectl/systemd/dr_nodectl.service.in#L1-L20)
- [dr_nodectl_run.sh:1-5](file://scripts/dr_nodectl_run.sh#L1-L5)

## 核心组件
本节对关键组件进行概览性说明，后续章节将深入分析其实现细节与交互关系。

- NodeCtl 主控制器
  - 负责初始化配置、建立 DDS 通道、连接 systemd 网关、注册模块、启动自动模块、循环处理命令与状态发布、周期性健康审计。
  - 提供 Init/Run/Stop 生命周期方法，内部维护运行标志、轮询间隔、审计间隔与上次审计时间点。

- 模块管理器 ModuleManager
  - 负责模块注册、初始化、自动启动、命令执行、状态变更事件队列与拉取、运行状态聚合与健康审计快照生成。
  - 内部维护模块字典、unit 到模块名映射、注册顺序、资源控制器实例，以及待处理单元事件队列。

- 模块条目 ModuleEntry
  - 表示单个模块的运行态信息，包含配置、systemd 单元状态、模块状态、错误码、崩溃计数、在线时长、活跃/子状态等。
  - 提供从 systemd 状态到模块状态的映射、构建运行时状态、更新单元状态、记录/清除最后错误等。

- systemd 网关 SystemdGateway
  - 封装与 systemd 的交互，提供 Start/Stop/Restart 单元、查询状态、订阅状态变更回调、轮询线程与状态缓存。
  - 内部维护订阅表、轮询线程、轮询间隔与运行标志。

- DDS 通信
  - 订阅者：监听服务主题上的请求，解析命令并入队至命令队列。
  - 发布者：按模块名动态创建发布通道，周期性发布模块状态。

- 配置 Config
  - 加载 YAML 配置，解析 DDS 域 ID、网络接口、主题名、健康检查与审计间隔、启动延时、就绪检查项、模块列表等。
  - 支持按 OS 类型过滤模块列表。

- 通用类型与错误码 types.hpp
  - 定义操作结果、模块状态、动作、命令枚举、错误码常量及常用转换函数。

章节来源
- [nodectl.hpp:18-47](file://src/dr_nodectl/include/dr_nodectl/nodectl.hpp#L18-L47)
- [nodectl.cpp:26-99](file://src/dr_nodectl/src/nodectl.cpp#L26-L99)
- [module_manager.hpp:17-58](file://src/dr_nodectl/include/dr_nodectl/core/module_manager.hpp#L17-L58)
- [module_entry.hpp:14-57](file://src/dr_nodectl/include/dr_nodectl/core/module_entry.hpp#L14-L57)
- [systemd_gateway.hpp:17-52](file://src/dr_nodectl/include/dr_nodectl/systemd/systemd_gateway.hpp#L17-L52)
- [dds_subscriber.hpp:15-34](file://src/dr_nodectl/include/dr_nodectl/dds/dds_subscriber.hpp#L15-L34)
- [dds_publisher.hpp:14-28](file://src/dr_nodectl/include/dr_nodectl/dds/dds_publisher.hpp#L14-L28)
- [config.hpp:26-58](file://src/dr_nodectl/include/dr_nodectl/common/config.hpp#L26-L58)
- [types.hpp:9-112](file://src/dr_nodectl/include/dr_nodectl/common/types.hpp#L9-L112)

## 架构总览
下图展示了 dr_nodectl 的整体架构与数据流：主控制器负责初始化与调度，模块管理器协调各模块生命周期，systemd 网关提供服务控制与状态订阅，DDS 作为跨进程通信通道承载命令与状态。

```mermaid
graph TB
subgraph "应用层"
NC["NodeCtl 主控制器"]
MM["模块管理器"]
ME["模块条目"]
SC["SystemdGateway"]
DP["DDS 发布者"]
DS["DDS 订阅者"]
CFG["Config 配置"]
end
subgraph "系统层"
SYS["systemd 单元"]
DDS["DDS 域"]
end
NC --> CFG
NC --> MM
NC --> DS
NC --> DP
MM --> ME
MM --> SC
SC --> SYS
DS --> NC
DP --> DDS
NC --> DDS
```

图表来源
- [nodectl.cpp:37-99](file://src/dr_nodectl/src/nodectl.cpp#L37-L99)
- [module_manager.hpp:25-34](file://src/dr_nodectl/include/dr_nodectl/core/module_manager.hpp#L25-L34)
- [systemd_gateway.hpp:21-30](file://src/dr_nodectl/include/dr_nodectl/systemd/systemd_gateway.hpp#L21-L30)
- [dds_subscriber.hpp:20-23](file://src/dr_nodectl/include/dr_nodectl/dds/dds_subscriber.hpp#L20-L23)
- [dds_publisher.hpp:16-20](file://src/dr_nodectl/include/dr_nodectl/dds/dds_publisher.hpp#L16-L20)
- [config.hpp:30-41](file://src/dr_nodectl/include/dr_nodectl/common/config.hpp#L30-L41)

## 详细组件分析

### NodeCtl 主控制器工作原理
NodeCtl 是整个系统的中枢，负责初始化、运行与停止。其初始化流程包括：加载配置、初始化 DDS、连接 systemd、注册模块、订阅单元状态、初始化模块、等待启动延时、执行就绪检查、启动自动模块、创建 DDS 订阅者与发布者，并注册信号处理器。运行阶段循环处理命令、处理单元状态变更、周期性发布状态、周期性健康审计；停止阶段关闭 DDS 通道与断开 systemd 连接。

```mermaid
sequenceDiagram
participant Main as "main.cpp"
participant NC as "NodeCtl"
participant CFG as "Config"
participant DDS as "DrDDSManager"
participant SG as "SystemdGateway"
participant MM as "ModuleManager"
participant DS as "DDSSubscriber"
participant DP as "DDSPublisher"
Main->>NC : 构造并调用 Init()
NC->>CFG : Load(config_path)
NC->>DDS : Init(domain_id, interface)
NC->>SG : Connect()
NC->>MM : RegisterModules()
NC->>SG : Subscribe(unit_name, callback)
NC->>MM : InitAllModules(gateway)
NC->>NC : 等待 StartupDelay
NC->>NC : ReadinessChecker : : Run(readiness_config)
NC->>MM : StartAutoModules(gateway)
NC->>DS : Init(service_topic, interface, domain_id)
NC->>DP : Init(status_topic, domain_id)
NC->>NC : 注册 SIGINT/SIGTERM 处理器
Main->>NC : Run()
loop 每次循环
NC->>NC : HandlePendingCommands()
NC->>NC : HandlePendingUnitUpdates()
NC->>DP : PublishModuleStatus(...)
NC->>NC : AuditHealthIfNeeded()
end
Main->>NC : Stop()
NC->>DS : Stop()
NC->>DP : Stop()
NC->>SG : Disconnect()
```

图表来源
- [main.cpp:35-47](file://src/dr_nodectl/src/main.cpp#L35-L47)
- [nodectl.cpp:37-99](file://src/dr_nodectl/src/nodectl.cpp#L37-L99)
- [nodectl.cpp:101-127](file://src/dr_nodectl/src/nodectl.cpp#L101-L127)
- [nodectl.cpp:136-180](file://src/dr_nodectl/src/nodectl.cpp#L136-L180)

章节来源
- [nodectl.hpp:18-47](file://src/dr_nodectl/include/dr_nodectl/nodectl.hpp#L18-L47)
- [nodectl.cpp:26-187](file://src/dr_nodectl/src/nodectl.cpp#L26-L187)
- [main.cpp:18-52](file://src/dr_nodectl/src/main.cpp#L18-L52)

### 模块管理器：注册机制、生命周期与启动顺序
模块管理器负责模块的注册、初始化、自动启动、命令执行与状态审计。模块注册基于配置文件中的模块列表，每个模块通过名称与 systemd 单元名建立映射，支持按 OS 类型过滤。模块的生命周期由 systemd 网关驱动，模块管理器根据命令与单元状态变化进行状态转换与事件处理。启动顺序通过 start_order 字段控制，支持预延时 pre_delay 以协调依赖服务的启动节奏。

```mermaid
classDiagram
class ModuleManager {
+RegisterModule(config)
+InitAllModules(gateway)
+StartAutoModules(gateway)
+ExecuteCommand(cmd, gateway, error_code)
+EnqueueUnitStateChange(unit_name, state)
+DrainPendingStateChanges()
+GetAllStatus() vector
+BuildAuditSnapshot() AuditSnapshot
+GetRegisteredModules() vector
}
class ModuleEntry {
+GetConfig() ModuleConfig
+GetState() ModuleState
+GetUnitState() UnitState
+BuildStatus() RuntimeStatus
+UpdateUnitState(new_state) TransitionResult
+SetLastError(error_code)
+ClearLastError()
}
class SystemdGateway {
+Connect() bool
+Disconnect() void
+StartUnit(unit_name) OperationResult
+StopUnit(unit_name) OperationResult
+RestartUnit(unit_name) OperationResult
+GetUnitState(unit_name, out) bool
+Subscribe(unit_name, cb) bool
+Unsubscribe(unit_name) void
}
ModuleManager --> ModuleEntry : "管理"
ModuleManager --> SystemdGateway : "依赖"
```

图表来源
- [module_manager.hpp:17-58](file://src/dr_nodectl/include/dr_nodectl/core/module_manager.hpp#L17-L58)
- [module_entry.hpp:14-57](file://src/dr_nodectl/include/dr_nodectl/core/module_entry.hpp#L14-L57)
- [systemd_gateway.hpp:17-52](file://src/dr_nodectl/include/dr_nodectl/systemd/systemd_gateway.hpp#L17-L52)

章节来源
- [module_manager.hpp:17-58](file://src/dr_nodectl/include/dr_nodectl/core/module_manager.hpp#L17-L58)
- [module_entry.hpp:14-57](file://src/dr_nodectl/include/dr_nodectl/core/module_entry.hpp#L14-L57)
- [systemd_gateway.hpp:17-52](file://src/dr_nodectl/include/dr_nodectl/systemd/systemd_gateway.hpp#L17-L52)

### DDS 通信架构：发布者与订阅者
DDS 通信采用 DrDDS 库实现，NodeCtl 在初始化阶段创建订阅者与发布者：
- 订阅者：绑定服务主题，接收外部命令请求，解析为内部命令并入队，等待主循环取出执行。
- 发布者：按模块名动态创建发布通道，周期性发布模块状态（名称、状态、错误码等）。

```mermaid
sequenceDiagram
participant Ext as "外部客户端"
participant DS as "DDSSubscriber"
participant Q as "CommandQueue"
participant NC as "NodeCtl"
participant MM as "ModuleManager"
participant SG as "SystemdGateway"
Ext->>DS : 请求服务(命令)
DS->>Q : 入队命令
NC->>NC : HandlePendingCommands()
NC->>Q : TryPop(cmd)
NC->>MM : ExecuteCommand(cmd, gateway, error_code)
MM->>SG : Start/Stop/Restart 单元
SG-->>MM : OperationResult
MM-->>NC : 执行结果
NC->>NC : PublishStatus()
NC->>DP : PublishModuleStatus(name, state, error_code)
```

图表来源
- [nodectl.cpp:82-94](file://src/dr_nodectl/src/nodectl.cpp#L82-L94)
- [nodectl.cpp:136-159](file://src/dr_nodectl/src/nodectl.cpp#L136-L159)
- [dds_subscriber.hpp:15-34](file://src/dr_nodectl/include/dr_nodectl/dds/dds_subscriber.hpp#L15-L34)
- [dds_publisher.hpp:14-28](file://src/dr_nodectl/include/dr_nodectl/dds/dds_publisher.hpp#L14-L28)

章节来源
- [nodectl.cpp:82-94](file://src/dr_nodectl/src/nodectl.cpp#L82-L94)
- [nodectl.cpp:136-159](file://src/dr_nodectl/src/nodectl.cpp#L136-L159)
- [dds_subscriber.hpp:15-34](file://src/dr_nodectl/include/dr_nodectl/dds/dds_subscriber.hpp#L15-L34)
- [dds_publisher.hpp:14-28](file://src/dr_nodectl/include/dr_nodectl/dds/dds_publisher.hpp#L14-L28)

### systemd 网关：服务控制与状态监控
SystemdGateway 提供与 systemd 的统一接口，包括连接/断开、单元启停、状态查询与订阅。内部维护订阅表与轮询线程，定期拉取单元状态并触发回调。NodeCtl 在初始化阶段为每个已注册模块订阅状态变更，以便模块管理器及时更新模块状态。

```mermaid
flowchart TD
Start(["Connect()"]) --> Sub["Subscribe(unit, cb)"]
Sub --> Poll["PollLoop(): 定时轮询"]
Poll --> Fetch["FetchUnitState(unit, out)"]
Fetch --> Diff{"状态变化?"}
Diff --> |是| Notify["回调通知<br/>EnqueueUnitStateChange(...)"]
Diff --> |否| Sleep["等待下次轮询"]
Notify --> Sleep
Sleep --> Poll
Poll --> StopCheck{"running_ 为 false?"}
StopCheck --> |否| Poll
StopCheck --> |是| Disconnect["Disconnect()"]
```

图表来源
- [systemd_gateway.hpp:21-30](file://src/dr_nodectl/include/dr_nodectl/systemd/systemd_gateway.hpp#L21-L30)
- [systemd_gateway.hpp:44-51](file://src/dr_nodectl/include/dr_nodectl/systemd/systemd_gateway.hpp#L44-L51)
- [nodectl.cpp:59-68](file://src/dr_nodectl/src/nodectl.cpp#L59-L68)

章节来源
- [systemd_gateway.hpp:17-52](file://src/dr_nodectl/include/dr_nodectl/systemd/systemd_gateway.hpp#L17-L52)
- [nodectl.cpp:50-68](file://src/dr_nodectl/src/nodectl.cpp#L50-L68)

### 配置文件详解与使用示例
dr_nodectl.yaml 包含三大部分：
- dds：DDS 域 ID、网络接口、服务主题、状态主题。
- process：健康检查间隔、审计间隔、启动延时、就绪检查项（网络接口、ping 目标、是否要求共享内存、是否要求时间同步、组播路由与接口、lo 组播要求、全局超时）。
- modules：模块清单，每项包含名称、描述、systemd 单元名、启用状态、自动启动、支持的 OS 类型、启动顺序、预延时等。

使用示例：
- 启动服务：systemd 服务模板会调用运行脚本 dr_nodectl_run.sh 并传入配置路径。
- 自定义配置：通过命令行 --config 指定配置文件路径。

章节来源
- [dr_nodectl.yaml:1-246](file://src/dr_nodectl/config/dr_nodectl.yaml#L1-L246)
- [dr_nodectl.service.in:13-13](file://src/dr_nodectl/systemd/dr_nodectl.service.in#L13-L13)
- [dr_nodectl_run.sh:1-5](file://scripts/dr_nodectl_run.sh#L1-L5)
- [main.cpp:19-29](file://src/dr_nodectl/src/main.cpp#L19-L29)

## 依赖关系分析
构建系统通过 CMake 配置依赖库与安装规则，关键依赖包括 drdds、yaml-cpp、log4cplus、pthread；并生成 systemd 服务文件与 polkit 规则文件。

```mermaid
graph TB
APP["dr_nodectl 可执行程序"] --> DRDDS["drdds 库"]
APP --> YAML["yaml-cpp"]
APP --> LOG["log4cplus"]
APP --> PTH["pthread"]
APP --> SYS["systemd 服务文件"]
APP --> POL["polkit 规则"]
```

图表来源
- [CMakeLists.txt:58-63](file://src/dr_nodectl/CMakeLists.txt#L58-L63)
- [CMakeLists.txt:31-35](file://src/dr_nodectl/CMakeLists.txt#L31-L35)
- [CMakeLists.txt:75-77](file://src/dr_nodectl/CMakeLists.txt#L75-L77)

章节来源
- [CMakeLists.txt:14-20](file://src/dr_nodectl/CMakeLists.txt#L14-L20)
- [CMakeLists.txt:58-63](file://src/dr_nodectl/CMakeLists.txt#L58-L63)
- [CMakeLists.txt:72-77](file://src/dr_nodectl/CMakeLists.txt#L72-L77)

## 性能考虑
- 循环节拍与健康审计
  - NodeCtl 的主循环间隔由配置决定，最小为 100ms；健康审计间隔最小为 1 秒，避免频繁日志输出与系统开销。
  - 建议根据硬件能力与业务需求调整 loop_interval_ms 与 audit_interval_sec，平衡实时性与资源占用。

- DDS 通信
  - 使用共享内存（SHM）与指定网络接口可降低网络开销；合理设置域 ID 与主题前缀，减少冲突与广播风暴。
  - 发布者按模块名动态创建通道，避免不必要的通道数量；发布频率应与业务需要匹配。

- systemd 轮询
  - 轮询间隔默认 1 秒，订阅多个单元时建议评估回调处理耗时，必要时拆分订阅或合并状态查询。

- CPU 亲和性
  - 运行脚本将进程绑定到 CPU1-3，避免占用 CPU0（系统中断保留），提升系统稳定性。

章节来源
- [nodectl.cpp:44-46](file://src/dr_nodectl/src/nodectl.cpp#L44-L46)
- [nodectl.cpp:161-180](file://src/dr_nodectl/src/nodectl.cpp#L161-L180)
- [dr_nodectl_run.sh:1-5](file://scripts/dr_nodectl_run.sh#L1-L5)

## 故障排查指南
- 初始化失败
  - 配置加载失败：检查配置文件路径与权限，确认 YAML 语法正确。
  - DDS 初始化失败：核对 domain_id 与 network_interface，确认 DrDDS 环境可用。
  - systemd 连接失败：确认 systemd 网关可用、具备相应权限。

- 命令执行失败
  - 检查命令枚举范围与模块是否存在；关注错误码（如 SYSTEMCTL_CONNECT_FAILED、UNIT_NOT_FOUND、PERMISSION_DENIED 等）。
  - 对于资源申请失败（RESOURCE_APPLY_FAILED），检查资源控制器策略与系统资源配额。

- 状态不一致
  - systemd 状态未及时更新：检查轮询线程是否运行、订阅是否成功。
  - 模块状态未反映真实情况：确认模块条目状态映射逻辑与 systemd 单元状态字段。

- 健康审计告警
  - 部分模块未激活：查看审计快照详情，定位具体单元与原因（网络、时间同步、共享内存、组播等）。

章节来源
- [nodectl.cpp:39-42](file://src/dr_nodectl/src/nodectl.cpp#L39-L42)
- [nodectl.cpp:83-94](file://src/dr_nodectl/src/nodectl.cpp#L83-L94)
- [nodectl.cpp:51-53](file://src/dr_nodectl/src/nodectl.cpp#L51-L53)
- [types.hpp:50-59](file://src/dr_nodectl/include/dr_nodectl/common/types.hpp#L50-L59)
- [nodectl.cpp:168-179](file://src/dr_nodectl/src/nodectl.cpp#L168-L179)

## 结论
dr_nodectl 通过清晰的模块化设计与稳健的系统集成，实现了对多服务单元的统一编排与监控。其以 NodeCtl 为核心，结合模块管理器、systemd 网关与 DDS 通信，形成“命令下发—状态上报—健康审计”的闭环。配合合理的配置与性能调优，可在复杂环境中保持高可靠与低延迟。

## 附录
- 常用命令
  - 启动服务：systemctl start dr_nodectl.service
  - 查看状态：systemctl status dr_nodectl.service
  - 查看日志：journalctl -u dr_nodectl.service -f
  - 自定义配置：dr_nodectl --config /path/to/dr_nodectl.yaml

- 扩展开发建议
  - 新增模块：在配置中添加模块项，设置正确的 unit_name、start_order、pre_delay 与 supported_os。
  - 新增命令：在命令枚举中添加新命令，完善模块管理器的命令到动作映射与执行分支。
  - 新增就绪检查：在 readiness_config 中增加检查项，必要时扩展就绪检查器。
  - 新增资源策略：在资源控制器中加入新的资源类型与分配策略。

章节来源
- [dr_nodectl.service.in:13-13](file://src/dr_nodectl/systemd/dr_nodectl.service.in#L13-L13)
- [dr_nodectl.yaml:24-246](file://src/dr_nodectl/config/dr_nodectl.yaml#L24-L246)
- [types.hpp:26-48](file://src/dr_nodectl/include/dr_nodectl/common/types.hpp#L26-L48)
- [module_manager.hpp:46-50](file://src/dr_nodectl/include/dr_nodectl/core/module_manager.hpp#L46-L50)