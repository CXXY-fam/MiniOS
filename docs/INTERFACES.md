# 模块接口

从 main.cpp 的 main 进入，加载硬件库与负载后由 Kernel::RunToCompletion 重复调用 StepTick。一次 tick 是一个模拟物理时钟周期。CPU 优先处理中断，再处理访存停顿、执行指令或空闲。

## 回调

回调是子系统发生事件时通知内核的函数。以 common/Types.h 的 IKernelCallbacks 为准。

|函数|联调时检查|
|---|---|
|OnProcessBlocked(pid, reason)|进程阻塞后离开运行状态|
|OnProcessWakeup(pid, io_boost)|完成后回到就绪队列，避免重复入队|
|OnSwapInComplete(pid, page_no, is_write)|换入完成后重试原访存指令|
|OnProcessTerminated(pid)|清理页框、锁、设备请求与磁盘块|
|OnHardwareIrqCycles(cycles)|中断服务周期只计一次|

例如 LOAD 缺页时，程序计数器 PC 保持在当前指令。换入完成、唤醒并再次调度后重试，命中才前进。以上为目标行为，初始框架仍有 TODO。
## Day 1 · 从一个时钟周期看 13 条指令

在 kernel/Kernel.cpp 的 StepTick 中，先接收新进程，再推进磁盘和设备。随后 CPU 只消耗一种周期。中断优先，其次是访存停顿，再次是执行指令，无进程可运行时记为空闲。满足检测条件时调用 CheckAndRecoverDeadlock，最后通知硬件并将时钟加一。第 1 天的死锁恢复函数仍待实现，后续进度见下文。

WorkloadLoader 将负载文本拆成操作码和参数。ExecuteOneCpuCycle 从当前进程的 PCB（保存进程状态的控制块）取出指令。PC 是下一条待执行指令的位置。

|指令|模块和调用关系|第 1 天状态|
|---|---|---|
|COMPUTE|PCB 的剩余计算周期递减，用完才 AdvancePC|框架已有|
|LOAD、STORE|C 的 TryAccess，缺页时由 E 的 RequestSwapIn 提交，A 在 OnSwapInComplete 中完成映射和唤醒|待接入|
|DISK_R、DISK_W|E 的 RequestDiskIO 提交后阻塞，StepDisks 完成后回调 OnProcessWakeup|待接入|
|BLK_ALLOC、BLK_FREE|E 的 AllocateBlocks、FreeBlock 同步修改磁盘块归属，PC 前进一次|本次接入|
|DEV_REQ|D 的 RequestDevice 区分假脱机和独占设备|待接入|
|LOCK、UNLOCK|D 的 AcquireResource、ReleaseResource 管理互斥与排队|待接入|
|FORK、WAIT|B 的 ForkCurrent、WaitCurrent 管理父子进程|待接入|
|EXIT|B 的 ExitCurrent 通知 OnProcessTerminated，释放内存、设备和磁盘资源|已有入口，完整退出逻辑待 B 补全|

### C 的 W2 缺页流程

`workloads/w2_vm_swap.wk` 配置了 3 个页框，每页 4096 字节。`STORE 100` 访问第 0 页，页内偏移为 100，`is_write=true`。以下是该页起初不在内存时的目标顺序：

1. **地址转换**：内核同步调用 `MemoryManager::TryAccess(pid, vaddr, is_write, out_page_no)`，通过引用取得页号。命中时更新页表项和页框的访问位、写脏位与访问序号，返回 `true`，PC 前进。缺页时累计缺页次数并返回 `false`，PC 留在 `STORE 100`。这里没有独立的地址转换回调。
2. **缺页阻塞**：内核调用 `DiskManager::RequestSwapIn(pid, page_no, is_write)`。请求提交到 0 号盘后，磁盘管理器回调 `Kernel::OnProcessBlocked(pid, STATE_BLOCKED_PF)`。内核核对当前 PID 后调用 `BlockCurrentProcess(reason)`，切换进程。没有磁盘时请求返回 `false`，不会触发阻塞回调。
3. **换入完成**：`StepDisks()` 在传输完成时按需调用 `OnHardwareIrqCycles(cycles)`，再回调 `Kernel::OnSwapInComplete(pid, page_no, is_write)`。内核应先调用 `MemoryManager::CompleteSwapIn`，取空闲帧或按 LRU / 改进 CLOCK 置换，建立页表和页框映射，再调用 `WakeupProcess(pid, true)`。进程再次获得 CPU 后重试 `STORE 100`，命中才进入 `LOAD 4200`。普通磁盘 I/O 才走 `OnProcessWakeup`，换入不应重复唤醒。

**初始框架 `0fd6893`**：`disk/DiskManager.cpp` 已有请求提交和回调分流，`kernel/Kernel.cpp` 已有阻塞处理，但 `LOAD/STORE` 仍走默认分支并跳过。`mem/MemoryManager.cpp` 中 `TryAccess` 只算页号、累计访问并固定返回 `true`；`CompleteSwapIn` 和内核的 `OnSwapInComplete` 仍为空。联调时需检查缺页前后 PC、映射建立顺序和唤醒次数。

### 磁盘块分配示例

BLK_ALLOC 0 6 里的 0 是盘号，6 是数量。内核把当前 PID 和两个参数传给 DiskManager。它先验证盘号，再由 HardDisk 检查空闲总量，按块号从小到大分配。框架用 64 个整数记录归属，0 代表空闲，正数代表占用者 PID。这样退出时可以按 PID 回收。

BLK_FREE 0 2 的第二个参数是块号。初始分到 0～5，释放 2 后仍持有 0、1、3、4、5。接口只接受盘号和块号，检查范围和占用状态，不做调用者身份校验。申请失败返回空列表，释放失败返回 false。内核报告失败并继续下一条指令。

### 复现

在工程根目录的 Windows PowerShell 中运行：

~~~powershell
.\MiniOS.exe --workload tests/blocks.wk --interactive
~~~

每输入一次 step，再输入 show i。五轮后输入 quit。两盘空闲块数依次为 (58,64)、(59,64)、(59,64)、(59,60)、(64,64)。第三轮故意申请 60 块，应出现一次失败提示。该测试只验证空间管理，不覆盖磁头调度。

## 设备、互斥锁与退出清理（D）

D 模块的详细接口、队列状态、等待图和退出清理契约见 [设备与锁接口梳理](DEVICE_LOCK_INTERFACES.md)。联调时重点确认：

- `DEV_REQ` 的独占设备与满假脱机队列会阻塞，但请求被接受后 PC 应只前进一次；不能靠 `RequestDevice` 的单个布尔值决定是否重执。
- `LOCK` 等待队列按 FIFO 移交，`UNLOCK` 只允许持有者释放，并在移交时只唤醒队首一次。
- `Kernel::OnProcessTerminated` 最终调用 `dev_mgr_->ReleaseAllForProcess(pid)`，必须同时清理活动设备、假脱机缓冲区、设备等待队列、持锁与锁等待队列。
- 当前 `ExecuteOneCpuCycle` 在可能已经 `DispatchNext` 后仍调用 `OnClockTick`，需要 A/B/D 在接入阻塞指令时确认时间片只计给本周期实际运行的进程。

## Day 2 · 组长分支的指令约定

截至 12 月 29 日下午，Kernel 已有 13 个操作码分支。以下描述基于 leader 的 2581039 加本次工作区改动。组长单支当时未含 C、D 新实现。本联调目录已接入两个模块，以下 PC 规则经联调沿用。

|操作|PC 何时前进|阻塞及唤醒|
|---|---|---|
|FORK|先调用 ForkCurrent，再推进父进程 PC|子进程从原 PC + 1 开始，避免跳过一条|
|WAIT|先推进一次，再调用 WaitCurrent|等待中的父进程由子进程退出路径唤醒。无子进程时直接继续|
|LOAD / STORE|仅命中时推进|缺页时由 RequestSwapIn 阻塞。换入回调先 CompleteSwapIn 再 WakeupProcess，唤醒后重试|
|DEV_REQ / LOCK / UNLOCK|提交一次后继续下一条|排队阻塞由 D 通过回调通知，返回 false 且未阻塞时记录告警|
|DISK_R / DISK_W|发起请求前推进一次|普通 I/O 完成后直接唤醒，不重发读写|

内存模块的 GetLastAccessCycles 约定返回硬件访问总周期，含指令执行的 1 周期。内核只计剩余停顿。合入 C 后用 W4 的 MmuCalls、MmuStall 与 MemStallCycles 复查。

死锁检测由 D 返回等待环中的 PID。内核在恢复开关开启时终止最大 PID，只有 ForceAbortProcess 成功才累加恢复次数。资源由退出回调回收，D 负责向等待者移交锁。

## 四人联调检查

W4 实测 MmuCalls=64，MmuStall 与 MemStallCycles 均为 188。W1、device_locks 和 paging_deadlock 均恢复一次死锁。执行指令前记录实际 PID，阻塞切换后只向原进程计费。
