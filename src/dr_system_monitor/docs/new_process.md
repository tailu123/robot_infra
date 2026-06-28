# 进程监控重构方案

> 本文档包含进程监控模块的完整重构方案：问题分析、方案设计、修改记录和测试结果。

---

## 一、重构动因

### 1.1 日志存储现状

基于 `system_status_node.2026_0415.log`（98MB，335,629行，运行12.62小时）的实测数据：

| 指标           | 数值           | 说明                                  |
| -------------- | -------------- | ------------------------------------- |
| 文件大小       | 98 MB / 12.62h | 每日约 185 MB                         |
| 配置初始化日志 | ~93% (~91MB)   | 占绝对主体，故障检测配置加载          |
| 实际监控数据   | ~7% (~7MB)     | CPU/Process/Memory/Network/Filesystem |
| 进程监控占比   | 监控数据的~80% | 约 5.5MB/12.5h，每日约 10.5MB         |

**采集频率配置**（来自 `system_monitor.cpp`）：

| 指标       | 间隔 | 频率   | 每小时次数 |
| ---------- | ---- | ------ | ---------- |
| CPU        | 5s   | 0.2Hz  | 720        |
| Process    | 5s   | 0.2Hz  | 720        |
| Memory     | 10s  | 0.1Hz  | 360        |
| Network    | 20s  | 0.05Hz | 180        |
| Filesystem | 100s | 0.01Hz | 36         |

### 1.2 进程监控问题分析

**重构前架构**：

```
collectFiltered(10) → 每5秒调用
  ├─ collect()               全量进程采集
  ├─ 生命周期检测            NEW / ACTIVE / DELETED
  ├─ detectAnomalies()       异常检测（6类阈值，使用累计值）
  ├─ filterNormalProcesses() TopN筛选（CPU/Mem各10个）
  └─ mergeResults(30)        合并去重，上限30个进程
```

**核心问题清单**：

| #   | 问题                   | 影响                                                    | 源码位置                               |
| --- | ---------------------- | ------------------------------------------------------- | -------------------------------------- |
| 1   | 阈值注释错误           | 代码 `300*1024*1024` 注释写 "500MB"                     | `system_types.h:128`                   |
| 2   | 异常检测使用累计值     | `minflt/ctx_vol` 等累计值随运行时间必然超阈值，大量误报 | `process_status_collector.cpp:364-396` |
| 3   | ACTIVE进程全量打印     | 87.8%的打印为ACT状态，绝大多数无状态变化                | `process_status_collector.cpp:545-555` |
| 4   | 无内核线程识别         | ksoftirqd/kworker/rcu_*等无区分地打印                   | 缺失功能                               |
| 5   | 每次打印进程过多       | mergeResults上限30，实际21-36个                         | `process_status_collector.cpp:550`     |
| 6   | 僵尸进程混在异常检测中 | Z状态进程作为异常的一种，不够突出                       | `process_status_collector.cpp:366-368` |

**生命周期统计**（日志实测）：

| 标记    | 含义   | 出现次数 | 占比  |
| ------- | ------ | -------- | ----- |
| NEW     | 新进程 | 10,934   | 4.3%  |
| ACT     | 活跃   | 222,169  | 87.8% |
| DEL     | 已删除 | 17,056   | 6.7%  |
| UNK/INV | 未知   | ~1,000   | 0.4%  |

### 1.3 问题影响量化

将 1.1 的日志数据与 1.2 的代码问题关联，核心浪费链路如下：

```
配置初始化日志占93% → 非进程模块问题，单独优化
进程监控占监控数据的80% → 核心优化对象
  └─ ACTIVE全量打印(87.8%) → 绝大多数无状态变化 → 日志浪费主因
  └─ 累计值误报 → 异常检测形同虚设 → 进一步加剧无效打印
  └─ 内核线程无筛选 → 低价值信息混杂 → 打印数量膨胀至21-36个
```

| 问题           | 直接影响                      | 日志浪费占比 |
| -------------- | ----------------------------- | ------------ |
| ACTIVE全量打印 | 87.8%的打印为无变化ACT状态    | ~70%         |
| 累计值异常误报 | 正常进程被标记为异常进入打印  | ~10%         |
| 内核线程无筛选 | ksoftirqd/kworker等低价值打印 | ~10%         |
| 阈值注释错误   | 300MB阈值被误认为500MB        | 间接影响     |

**结论**：进程监控模块存在"检测不准 → 筛选不精 → 打印过多"的连锁问题，需要从检测算法（增量替代累计）和筛选策略（分类+TopN）两个维度同时重构。

---

## 二、改进目标

1. **修复已知Bug**：阈值注释错误 + ULL溢出保护
2. **增量异常检测**：delta值替代累计值
3. **僵尸进程独立**：Z状态进程与NEW/DELETED同级，独立提取
4. **精简打印**：每次 = NEW + DELETED + ZOMBIE + ACTIVE TopN(≤10)
5. **内核线程平等参与**：不过滤，依赖资源排名自然筛选
6. **统一格式**：不实施差异化打印策略
7. **复用框架**：printer/mapper/publisher/主循环不变

**预期效果**：

| 指标             | 重构前     | 重构后           | 改善     |
| ---------------- | ---------- | ---------------- | -------- |
| 每次打印ACTIVE数 | 21-36      | ≤10              | ~65%↓    |
| 总打印进程数     | 21-36      | ~12-15           | ~50%↓    |
| 异常检测准确性   | 累计值误报 | 增量值精准       | 大幅提升 |
| 内核线程         | 全部打印   | 仅高资源进入TopN | 减少噪音 |

---

## 三、重构方案设计

### 3.1 架构变更范围

```
修改的文件：
  ├─ src/dr_system_monitor/src/system_types.h                        ← 修复注释 + 增量阈值 + delta字段
  ├─ src/dr_system_monitor/src/collector/process_status_collector.h   ← 新增 last_accumulated_values_ + friend测试类
  ├─ src/dr_system_monitor/src/collector/process_status_collector.cpp ← 重构核心流程
  └─ src/dr_system_monitor/test/test_process_status_collector.cpp     ← 新增20个测试用例

不修改的文件：
  ├─ src/dr_system_monitor/src/system_monitor.cpp       ← 主循环不变
  ├─ src/dr_system_monitor/src/printer/                 ← 打印格式不变
  ├─ src/dr_system_monitor/src/mapper/                  ← 映射逻辑不变
  └─ src/dr_system_monitor/src/publisher/               ← 发布逻辑不变
```

### 3.2 collectFiltered() 新流程

```
collectFiltered(top_n_limit = 10)
│
├─ Step 1: 增量值计算 (新增)
│   ├─ 查询 last_accumulated_values_[pid]
│   ├─ delta_minflt = minflt - last_minflt (>=保护)
│   ├─ delta_majflt = majflt - last_majflt
│   ├─ delta_ctx_vol = ctx_vol - last_ctx_vol
│   ├─ delta_ctx_invol = ctx_invol - last_ctx_invol
│   └─ 更新缓存，首次采集delta=0
│
├─ Step 2: 生命周期检测 (复用)
│   ├─ NEW:     PID首次出现 或 PID重用(cmd改变)
│   └─ ACTIVE:  PID存在且cmd未变
│
├─ Step 3: DELETED检测
│   ├─ 上次存在本次不存在 → state="X", LIFECYCLE_DELETED
│   └─ 清理 last_accumulated_values_ 缓存
│
├─ Step 4: 分离进程 (核心改动)
│   ├─ new_procs     ← LIFECYCLE_NEW      → 全部保留
│   ├─ zombie_procs  ← state=="Z"(非NEW)  → 全部保留 (独立类别)
│   └─ active_procs  ← 其余               → 进入筛选
│
├─ Step 5: ACTIVE筛选
│   ├─ 5a. detectAnomalies(active) → 增量阈值检测
│   ├─ 5b. filterNormalProcesses(active, N) → TopN排名
│   └─ 5c. mergeResults(anomalies, normals, N) → 合并上限N
│
├─ Step 6: 组装结果
│   └─ result = NEW + DELETED + ZOMBIE + filtered_active(≤10)
│
└─ Step 7: 更新缓存
    ├─ lifecycle_history_
    └─ last_full_snapshot_
```

**与重构前的关键差异**：

| 方面       | 重构前           | 重构后                   |
| ---------- | ---------------- | ------------------------ |
| 增量计算   | 无               | 新增Step 1               |
| 僵尸进程   | 混在异常检测中   | 独立提取，与NEW/DEL同级  |
| 进程分离   | 不分离           | 按lifecycle+state分为4类 |
| ACTIVE筛选 | 全量参与，上限30 | 仅active参与，上限10     |
| 异常检测   | 累计值           | 增量值(delta)            |

### 3.3 增量异常检测策略

| 检测项       | 重构前（累计值）             | 重构后（增量值）                       | 新阈值          |
| ------------ | ---------------------------- | -------------------------------------- | --------------- |
| 页面错误     | `minflt+majflt > 10000`      | `delta_minflt+delta_majflt > 1000`     | 200次/秒 × 5秒  |
| 上下文切换   | `ctx_vol+ctx_invol > 10000`  | `delta_ctx_vol+delta_ctx_invol > 5000` | 1000次/秒 × 5秒 |
| 僵尸进程     | `state=="Z"` 在isAnomalous中 | 独立提取，不在isAnomalous中            | -               |
| FD/线程/内存 | 不变                         | 不变                                   | -               |

### 3.4 内核线程处理策略

**策略：不过滤，平等参与排名。**

- 内核线程特征：`/proc/[pid]/status` 无 `VmSize:` 行
- 新增 `isKernelThread()` 辅助函数（仅标识，不过滤）
- 低资源内核线程（RSS=0, CPU≈0）自然不进入TopN
- 高资源内核线程（如kworker处理大量IO）正常进入Top10

---

## 四、详细修改记录

### 4.1 system_types.h

1. **修复注释Bug + ULL保护**：`300 * 1024 * 1024` → `300ULL * 1024 * 1024`，注释 `(500MB)` → `(300MB)`
2. **新增增量阈值**：`DEFAULT_DELTA_PAGE_FAULT_THRESHOLD = 1000`，`DEFAULT_DELTA_CTX_SWITCH_THRESHOLD = 5000`
3. **ProcessInfo新增delta字段**：`delta_minflt`、`delta_majflt`、`delta_ctx_vol`、`delta_ctx_invol`（仅内部使用，不映射到DDS）

### 4.2 process_status_collector.h

1. **新增 `#include <tuple>`**
2. **新增 `last_accumulated_values_`**：`std::map<int, std::tuple<uint64_t,uint64_t,uint64_t,uint64_t>>`
3. **新增 `friend class ProcessStatusCollectorTest`**（`#ifdef BUILD_TESTING`）

### 4.3 process_status_collector.cpp

1. **新增 `isKernelThread()` 静态函数**（约第86行）
2. **修改 `isAnomalous()`**：
   - 移除僵尸检测（`state=="Z"`），僵尸进程在collectFiltered中独立处理
   - 页面错误改用 `delta_minflt + delta_majflt > DEFAULT_DELTA_PAGE_FAULT_THRESHOLD`
   - 上下文切换改用 `delta_ctx_vol + delta_ctx_invol > DEFAULT_DELTA_CTX_SWITCH_THRESHOLD`
3. **重写 `collectFiltered()`**：
   - 新增Step 1（增量值计算），带溢出保护 `(p.minflt >= last_minflt) ? diff : 0`
   - 新增Step 4（进程分离）：NEW / ZOMBIE / ACTIVE三路分流
   - Step 5 筛选范围从全量改为仅active_procs，上限从30改为top_n_limit(10)
   - Step 6 组装顺序：NEW + DELETED + ZOMBIE + filtered_active
   - 空集合时清理 `last_accumulated_values_`

### 4.4 test_process_status_collector.cpp (新增)

20个测试用例覆盖：

| 类别     | 测试用例                           | 验证内容                                  |
| -------- | ---------------------------------- | ----------------------------------------- |
| 异常检测 | IsAnomalous_NormalProcess          | 正常进程不触发                            |
|          | IsAnomalous_ZombieNotDetected      | 僵尸进程不再由isAnomalous检测             |
|          | IsAnomalous_FdLeak                 | FD > 500 触发                             |
|          | IsAnomalous_ThreadLeak             | 线程 > 100 触发                           |
|          | IsAnomalous_HighMemory             | RSS > 300MB 触发                          |
|          | IsAnomalous_DeltaPageFaults        | 增量页面错误检测（累计高但delta低不触发） |
|          | IsAnomalous_DeltaCtxSwitch         | 增量上下文切换检测                        |
|          | IsAnomalous_FirstCollectionSafe    | 首次采集delta=0不误判                     |
| 异常集合 | DetectAnomalies_Mixed              | 混合场景正确检出                          |
| TopN筛选 | FilterNormal_TopN                  | CPU+内存合并去重                          |
|          | FilterNormal_DifferentTopCpuAndMem | CPU和内存TopN不同时的合并                 |
|          | FilterNormal_Empty                 | 空输入处理                                |
| 合并去重 | MergeResults_AnomalyPriority       | 异常优先                                  |
|          | MergeResults_MaxTotalLimit         | 上限限制                                  |
| 内核线程 | KernelThread_LowResourceExcluded   | 低资源不进TopN                            |
|          | KernelThread_HighResourceIncluded  | 高资源正常进TopN                          |
| 分类逻辑 | CategorySeparation_Logic           | NEW/ZOMBIE/ACTIVE正确分流                 |
|          | AssemblyOrder                      | 组装顺序正确                              |
|          | ActiveTopN_Limit                   | 大量ACTIVE时限制≤10                       |
|          | ActiveTopN_ManyAnomalies           | 异常多时受上限控制                        |

---

## 五、不修改的模块

| 模块      | 文件                                           | 原因                                                                |
| --------- | ---------------------------------------------- | ------------------------------------------------------------------- |
| Printer   | `src/printer/system_status_printer.h/.cpp`     | 统一20字段格式不变                                                  |
| Mapper    | `src/mapper/system_status_mapper.h/.cpp`       | delta字段不映射到DDS                                                |
| Publisher | `src/publisher/system_status_publisher.h/.cpp` | 发布逻辑不变                                                        |
| 主循环    | `src/system_monitor.cpp`                       | `collectFiltered()→mapProcess()→format()→pubProcesses()` 调用链透明 |

---

## 六、风险评估

| 风险项         | 说明                        | 缓解措施                                  |
| -------------- | --------------------------- | ----------------------------------------- |
| 首次采集       | delta=0，不满足任何增量阈值 | 设计如此，第二周期开始准确                |
| PID重用        | 新进程可能获得旧PID         | cmd变化检测 → NEW，累计值缓存被覆盖       |
| 短暂进程(<5s)  | 采样间隙创建和退出          | 在采样时捕获为NEW，下次捕获为DELETED      |
| 高资源内核线程 | 不过滤内核线程              | 设计如此：高资源说明有真实问题            |
| 累计值溢出     | 计数器回绕                  | `>=` 保护：`(current >= last) ? diff : 0` |
| delta字段与DDS | ProcessInfo新增4字段        | mapper不映射，不影响下游                  |

---

## 七、编译测试结果

**测试环境**：Docker `ysc_focal_ros2:amd64.1.0.4`，GCC 9.4.0，C++17

**编译**：`cmake -DBUILD_TESTING=ON .. && make -j8` ✅ 成功

**测试结果**：`ctest --output-on-failure`

```
ProcessStatusCollectorTest.IsAnomalous_NormalProcess ..............   Passed
ProcessStatusCollectorTest.IsAnomalous_ZombieNotDetected ..........   Passed
ProcessStatusCollectorTest.IsAnomalous_FdLeak .....................   Passed
ProcessStatusCollectorTest.IsAnomalous_ThreadLeak .................   Passed
ProcessStatusCollectorTest.IsAnomalous_HighMemory .................   Passed
ProcessStatusCollectorTest.IsAnomalous_DeltaPageFaults ............   Passed
ProcessStatusCollectorTest.IsAnomalous_DeltaCtxSwitch .............   Passed
ProcessStatusCollectorTest.IsAnomalous_FirstCollectionSafe ........   Passed
ProcessStatusCollectorTest.DetectAnomalies_Mixed ..................   Passed
ProcessStatusCollectorTest.FilterNormal_TopN ......................   Passed
ProcessStatusCollectorTest.FilterNormal_DifferentTopCpuAndMem .....   Passed
ProcessStatusCollectorTest.FilterNormal_Empty .....................   Passed
ProcessStatusCollectorTest.MergeResults_AnomalyPriority ...........   Passed
ProcessStatusCollectorTest.MergeResults_MaxTotalLimit .............   Passed
ProcessStatusCollectorTest.KernelThread_LowResourceExcluded .......   Passed
ProcessStatusCollectorTest.KernelThread_HighResourceIncluded ......   Passed
ProcessStatusCollectorTest.CategorySeparation_Logic ...............   Passed
ProcessStatusCollectorTest.AssemblyOrder ..........................   Passed
ProcessStatusCollectorTest.ActiveTopN_Limit .......................   Passed
ProcessStatusCollectorTest.ActiveTopN_ManyAnomalies ...............   Passed

96/97 tests passed (1 pre-existing failure: test_fault_detector_manager link issue)
新增20个测试全部通过，已有76个测试全部通过
```
