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

在 kernel/Kernel.cpp 的 StepTick 中，先接收新进程，再推进磁盘和设备。随后 CPU 只消耗一种周期。中断优先，其次是访存停顿，再次是执行指令，无进程可运行时记为空闲。满足检测条件时调用 CheckAndRecoverDeadlock，最后通知硬件并将时钟加一。死锁恢复函数仍待实现。

WorkloadLoader 将负载文本拆成操作码和参数。ExecuteOneCpuCycle 从当前进程的 PCB（保存进程状态的控制块）取出指令。PC 是下一条待执行指令的位置。

|指令|模块和调用关系|当前状态|
|---|---|---|
|COMPUTE|PCB 的剩余计算周期递减，用完才 AdvancePC|框架已有|
|LOAD、STORE|C 的 TryAccess，缺页时由 E 的 RequestSwapIn 提交，A 在 OnSwapInComplete 中完成映射和唤醒|待接入|
|DISK_R、DISK_W|E 的 RequestDiskIO 提交后阻塞，StepDisks 完成后回调 OnProcessWakeup|待接入|
|BLK_ALLOC、BLK_FREE|E 的 AllocateBlocks、FreeBlock 同步修改磁盘块归属，PC 前进一次|本次接入|
|DEV_REQ|D 的 RequestDevice 区分假脱机和独占设备|待接入|
|LOCK、UNLOCK|D 的 AcquireResource、ReleaseResource 管理互斥与排队|待接入|
|FORK、WAIT|B 的 ForkCurrent、WaitCurrent 管理父子进程|待接入|
|EXIT|B 的 ExitCurrent 通知 OnProcessTerminated，释放内存、设备和磁盘资源|已有入口，完整退出逻辑待 B 补全|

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
