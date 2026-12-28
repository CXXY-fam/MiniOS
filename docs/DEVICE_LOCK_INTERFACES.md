# 设备、互斥锁与死锁接口梳理（成员 D · Day 1）

依据 `dev/DeviceManager.h`、`dev/DeviceManager.cpp`、`kernel/Kernel.cpp`、`proc/ProcessManager.cpp` 与 `common/Types.h` 整理。Day 1 只明确接口和协作契约，第二天在 `dev/DeviceManager.cpp` 实现，不改动其他成员负责的算法。

## 1. 核心对象与状态

| 结构 | 字段 | 当前约定 |
|---|---|---|
| `DeviceJob` | `pid`、`duration` | `duration < 1` 在构造时归一为 1；表示一个待执行的外设作业。 |
| `DeviceControlBlock` | `dev_id`、`name`、`type`、`active_pid`、`remaining_ticks`、`spool_capacity`、`spool_buffer`、`wait_queue` | `active_pid == -1` 表示空闲；忙碌时 `remaining_ticks > 0`。`spool_buffer` 是假脱机缓冲区，`wait_queue` 是 FIFO 等待队列。 |
| `ResourceLock` | `res_id`、`holder_pid`、`wait_queue` | `holder_pid == -1` 表示空闲；`wait_queue` 保存等待该锁的 PID，按 FIFO 移交。 |

构造函数注册两台外设和 8 把互斥锁（设备号与锁号是两套独立编号）：

| ID | 名称 | 类型 | 规则 |
|---|---|---|---|
| 0 | `Printer-SPOOL` | `DEV_SPOOLING` | `spool_capacity = 3`；提交后异步执行，不阻塞提交进程。 |
| 1 | `Scanner-EXCL` | `DEV_EXCLUSIVE` | 独占使用，直到 `duration` 个周期结束才唤醒占用进程。 |
| 0～7 | `ResourceLock` | 互斥锁 | 与设备号独立编号；`AcquireResource` / `ReleaseResource` 管理，共 `MAX_RESOURCES = 8` 把。 |

统一阻塞状态为 `STATE_BLOCKED_DEV`。设备完成后的唤醒统一通过 `IKernelCallbacks::OnProcessWakeup(pid, true)` 回到 `ProcessManager`；被唤醒的进程不是继续执行阻塞指令，而是执行下一条指令（缺页 `LOAD/STORE` 的重执规则不适用于本模块）。

## 2. 对外接口与内部辅助

| 接口 | 调用者与时机 | 输入 | 预期返回值与副作用 |
|---|---|---|---|
| `StepDevices()` | `Kernel::StepTick` 每个物理周期开头 | 无 | 推进所有 `active_pid != -1` 设备的 `remaining_ticks`。到期后完成当前作业，按设备类型唤醒或继续出队下一个作业；假脱机设备释放槽位后从 `wait_queue` 补入 `spool_buffer` 并唤醒等待者。 |
| `RequestDevice(pid, dev_id, duration)` | `Kernel::ExecuteOneCpuCycle` 执行 `OP_DEV_REQ` | PID、设备号、服务周期 | 校验设备号；独占设备为空闲则启动，否则进入 `wait_queue`，两种路径都调用 `OnProcessBlocked(pid, STATE_BLOCKED_DEV)`。假脱机设备空闲直接启动、缓冲区未满则入 `spool_buffer`，均不阻塞并返回 `true`；缓冲区满则入 `wait_queue`、阻塞并返回 `false`。 |
| `AcquireResource(pid, res_id)` | `Kernel::ExecuteOneCpuCycle` 执行 `OP_LOCK` | PID、`0～7` 的锁号 | 锁空闲或已由本 PID 持有时直接成功并返回 `true`；被其他 PID 持有时去重加入 `wait_queue`、调用 `OnProcessBlocked` 并返回 `false`。 |
| `ReleaseResource(pid, res_id)` | `Kernel::ExecuteOneCpuCycle` 执行 `OP_UNLOCK` | PID、锁号 | 只有持有者可释放。若等待队列非空，将锁直接移交给队首 PID 并调用 `OnProcessWakeup(next_pid, true)`；否则将 `holder_pid` 置为 -1。非法锁号或非持有者返回 `false`。 |
| `DetectDeadlock(cycle_out)` | `Kernel::CheckAndRecoverDeadlock`、交互命令 `check_dl` | 输出参数 `cycle_out` | 构建等待图并三色 DFS；无环时清空 `cycle_out` 并返回 `false`，有环时写入环上 PID 序列并返回 `true`。只检测，不修改队列或进程状态。 |
| `DfsDetectCycle(node, adj, color, path, cycle_out)` | `DetectDeadlock` 内部 | 当前节点、邻接表、三色数组、递归路径、输出环 | 白色 0 未访问、灰色 1 在当前路径、黑色 2 已完成；遇到灰色后继节点时，从 `path` 中截取闭环写入 `cycle_out`。 |
| `ReleaseAllForProcess(pid)` | `Kernel::OnProcessTerminated` | 被终止或强制中止的 PID | 回收该 PID 在所有外设队列、活动作业和互斥锁中的残留；把可移交的锁或设备作业交给存活等待者，不得唤醒已终止的 PID。必须可重复调用。 |
| `CountHeldLocks()` | `Kernel::CollectMetrics`、界面快照 | 无 | 返回 `holder_pid != -1` 的锁数量；全部进程退出后应为 0。 |
| `HasActiveDevices()` | `Kernel::IsFinished`、`Kernel::StepTick` | 无 | 任一设备处于活动状态或仍有 `spool_buffer` / `wait_queue` 项时返回 `true`，用于防止内核提前结束。 |
| `PrintDeviceSnapshot()` | 交互命令 `show dev` | 无 | 只读输出活动 PID、剩余周期、假脱机队列和等待队列长度，不改变状态。 |

## 3. 设备请求与完成时序

### 独占设备

1. 运行进程执行 `DEV_REQ 1 t`，进入 `RequestDevice(pid, 1, t)`。
2. 设备空闲时写入 `active_pid = pid`、`remaining_ticks = t`；忙碌时将 `DeviceJob(pid, t)` 加入 `wait_queue`。
3. `RequestDevice` 调用 `OnProcessBlocked(pid, STATE_BLOCKED_DEV)`，`ProcessManager::BlockCurrentProcess` 把进程置为阻塞态并调度下一进程。
4. 每个周期 `StepDevices` 将 `remaining_ticks` 减 1；归零时调用 `OnProcessWakeup(done_pid, true)`，再开始下一个等待作业。
5. 队列中的独占作业在真正获得设备前保持阻塞，直到自己完成才唤醒。

### 假脱机设备

1. 空闲：直接写 `active_pid` 和 `remaining_ticks`，不阻塞并返回 `true`。
2. 忙碌且 `spool_buffer.size() < spool_capacity`：把作业追加到 `spool_buffer`，不阻塞并返回 `true`。
3. 忙碌且缓冲区已满：把作业加入 `wait_queue`，调用 `OnProcessBlocked(pid, STATE_BLOCKED_DEV)` 并返回 `false`。
4. 当前作业完成时：优先从 `spool_buffer` 队首启动下一作业；若 `wait_queue` 非空，则取一个等待作业补入 `spool_buffer`，并调用 `OnProcessWakeup(waiting_pid, true)` 只唤醒这一次。
5. 假脱机作业的原提交者早已返回，不得在作业完成时再次唤醒原 PID；只有因缓冲区满而阻塞的等待者才需要唤醒。

## 4. 互斥锁与等待队列

- `LOCK r`：锁空闲或 `holder_pid == pid` 时成功；若由其他进程持有，则将当前 PID 去重后加入 `wait_queue`、置 `STATE_BLOCKED_DEV`、返回 `false`。
- `UNLOCK r`：只有 `holder_pid == pid` 才能释放。队首等待者直接接管锁并收到一次 `OnProcessWakeup(next_pid, true)`；空闲锁不产生回调。
- `ProcessManager::WakeupProcess` 目前没有就绪队列去重保护，因此 `DeviceManager` 每次状态转换只能唤醒目标 PID 一次；`ReleaseAllForProcess` 也不得对已终止 PID 发唤醒。
- 等待图（WFG）中，节点为 PID：若进程 `A` 位于锁的 `wait_queue`，且该锁的持有者为 `B`，则建立有向边 `A -> B`。对锁的等待边做三色 DFS，即可检测 `A -> B -> ... -> A` 的环。正常情况下同一个进程不会同时等待多把锁，因为它在第一把锁上已经阻塞；但实现仍应容忍重复 PID 和脏队列。

## 5. 退出与强杀清理

`ProcessManager::ExitCurrent` / `ForceAbortProcess` 最终调用 `Kernel::OnProcessTerminated(pid)`，当前内核顺序为：释放内存页框 → `dev_mgr_->ReleaseAllForProcess(pid)` → 回收磁盘块。`ReleaseAllForProcess(pid)` 是设备与锁模块的唯一总清理入口，至少覆盖：

1. 从每台设备的 `spool_buffer` 与 `wait_queue` 删除 `job.pid == pid` 的作业。
2. 若某设备的 `active_pid == pid`：
   - 清除活动状态，不唤醒该 PID；
   - 假脱机设备从下一作业继续运行，并按容量规则补充 `spool_buffer`、唤醒因满而等待的存活进程；
   - 独占设备若 `wait_queue` 非空，则启动队首作业但仍保持其阻塞，直到计时结束再唤醒。
3. 从每把锁的 `wait_queue` 删除该 PID，防止死进程留在等待图中。
4. 对 `holder_pid == pid` 的锁，若存在存活等待者则移交给队首并唤醒一次，否则置为 -1。
5. 清理函数应幂等，重复调用不能重复入队、重复唤醒或产生负的剩余周期。

清理完成后，`CountHeldLocks()` 和 `HasActiveDevices()` 应如实反映是否还有存活资源使用者；所有用户进程正常退出后，两项计数和 `Leaked Locks` 都应为 0。

## 6. 死锁检测与恢复链路

```text
Kernel::StepTick
  └─ 周期性/空闲条件满足时调用 CheckAndRecoverDeadlock()
       ├─ dev_mgr_->DetectDeadlock(cycle)
       │    └─ 遍历 ResourceLock，按 waiter -> holder 建 WFG，三色 DFS
       └─ 发现环：选环上最大 PID 作为 victim
            └─ proc_mgr_->ForceAbortProcess(victim, tick)
                 └─ 级联终止
                      └─ Kernel::OnProcessTerminated(victim)
                           └─ dev_mgr_->ReleaseAllForProcess(victim)
                                └─ 解锁/移交，唤醒存活等待者
```

`DetectDeadlock` 与 `ReleaseAllForProcess` 都依赖 `device` 模块维护的队列一致；`deadlocks_detected_` 只在检测到环时递增，`deadlocks_recovered_` 只在强制终止 victim 后递增。恢复后下一轮检测必须不再看到同一已终止 PID 的等待边。

## 7. 与内核联调时的两个关键契约

### 7.1 阻塞指令的程序计数器（PC）

`OP_DEV_REQ`、`OP_LOCK`、`OP_UNLOCK` 是“提交型”指令：一旦请求被接受（包括进入等待队列而阻塞），进程被唤醒后应从**下一条指令**继续，而不是重复执行原指令。`RequestDevice` 的返回值不能单独作为推进 PC 的唯一依据：现有注释只明确假脱机成功返回 `true`、满队列阻塞返回 `false`，独占设备分支的返回值口径尚未明确，而它同样会在请求被接受后阻塞。

建议 `Kernel::ExecuteOneCpuCycle` 采用如下顺序：

1. 调用 `RequestDevice` / `AcquireResource` / `ReleaseResource`；
2. 若请求有效或被接受，立即 `pcb->AdvancePC()`（即使 PCB 已被转为 `STATE_BLOCKED_DEV`）；
3. 非法设备号、越界锁号或非持有者释放只记录告警并推进 PC，避免进程反复执行同一条无效指令；
4. 只有 `LOAD/STORE` 缺页换入需要保持 PC 并重执原指令，这不是 D 模块的语义。

该条需要与 A 在 `Kernel.cpp` 的 `#5` 联调、与 B 的 `WakeupProcess` 契约保持一致。

### 7.2 阻塞后的时间片计费

当前 `Kernel::ExecuteOneCpuCycle` 在 `OnProcessBlocked` 可能已经触发 `ProcessManager::DispatchNext()` 后，于函数末尾仍无条件调用 `proc_mgr_->OnClockTick(current_tick_)`。这会把本周期的时间片消耗记到**新调度出的进程**上，并可能让阻塞进程提前跳过一个时间片。建议在阻塞或切换发生后跳过该次 `OnClockTick`，或者只对入口处记录的 `pid` 在其仍为当前运行进程时计费；该问题需要在 A/B 的实现中统一处理。

## 8. Day 1 本地验证记录

环境：Windows，命令行为 PowerShell；`C:\MinGw\bin\g++.exe` 版本 6.3.0，`-std=c++11 -static`，源码根目录为当前工程。个人身份文件 `common/MemberConfig.h` 仅保存在本地（已被 `.gitignore` 排除），未提交。

| 项目 | 结果 |
|---|---|
| MiniOS 构建 | 9 个 `.cpp` 单元全部编译链接成功，退出码 0 |
| `hw_probe_demo` 构建 | 编译链接成功，退出码 0 |
| W1 `w1_lifecycle_ipc.wk` | 退出码 0；25 ticks、3 个完成进程；跳过 10 条指令；泄漏 0/0/0 |
| W2 `w2_vm_swap.wk` | 退出码 0；15 ticks、2 个完成进程；跳过 13 条指令；泄漏 0/0/0 |
| W3 `w3_dev_disk.wk` | 退出码 0；21 ticks、4 个完成进程；跳过 12 条指令；泄漏 0/0/0 |
| `hw_probe_demo.exe` | 退出码 0；HAL ABI 202602；2 页工作集 TLB 命中 38、未命中 2 |
| `MiniOS.dev` 兼容性 | 21 个工程单元与当前源文件清单一致，`CppCompiler=-std=c++11`、输出名为 `MiniOS.exe`；当前终端环境未检测到 Dev-C++ 5.11 / CLion 图形界面，IDE 内 F9 需在已安装环境复核 |

本次跳过指令属于初始框架 TODO 预期行为，不代表 D 模块已通过功能验收；Day 2 实现后再用 W1～W3 与 `tools/accept.bat` 复测。

## 9. Day 2 实现检查单

- [ ] 明确独占 `RequestDevice` 的返回值口径，并覆盖 `RequestDevice` / `AcquireResource` / `ReleaseResource` 的边界输入。
- [ ] 独占设备 FIFO 等待、假脱机容量 3、缓冲区补位和一次性唤醒。
- [ ] 8 把锁的持有、重复申请、释放移交和非法释放。
- [ ] 三色 DFS 的环路径、无环图、重复等待者和最大 PID victim 选择。
- [ ] `ReleaseAllForProcess` 对活动设备、两类队列、持锁与等锁的全量回收。
- [ ] 与 A/B 确认 PC 推进和 `OnClockTick` 计费顺序，再接入 W1～W3 联调。