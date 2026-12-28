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
