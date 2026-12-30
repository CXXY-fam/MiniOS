# 第五天 · 设备与死锁模块验收（成员 D，#20）

验收日期：2027-01-01  
验收基线：`main da5aabd`（PR #32、#34、#35 已合并；验收时无 open PR）  
环境：Windows，MinGW GCC 6.3，C++11，`-static`，课程 HAL ABI 202602

## 1. 验收范围

按任务卡 #20 对成员 D 负责的 `dev/DeviceManager` 及相关跨模块链路做最终验收：

1. 复测 W1、W3，确认设备请求、锁等待、死锁恢复和资源回收；
2. 用真实 `DeviceManager` 做可重复的死锁发现、victim 强杀和锁移交演示；
3. 回归单元测试、死锁专项负载、磁盘、分页和中断策略；
4. 核对零泄漏、默认中断策略和最新主线基线。

## 2. 完整自检与性能

在 `main da5aabd` 上重新编译并执行 `tools/accept.py`：

- 基础功能：W1/W2/W3 八项全部通过，**60/60**；所有资源泄漏计数为 0；
- W4：正确性通过，**448 周期、平均周转 119.39、最大带权周转 17.47、IRQ 204、参考分 100/100**；
- W1 单独运行：25 周期，完成 4 个进程，死锁检测 1 次、恢复 1 次，泄漏 0/0/0；
- W3 单独运行：62 周期，完成 4 个进程，设备互斥和磁盘 I/O 通过，泄漏 0/0/0。

|入口|结果|泄漏|备注|
|---|---|---:|---|
|`tools/accept.py`|W1～W3 60/60；W4 正确性通过、100/100|0/0/0|main da5aabd|
|W1|25 ticks，4 完成，Det=1/Rec=1|0/0/0|死锁恢复通过|
|W3|62 ticks，4 完成|0/0/0|设备与磁盘通过|
|`tests/device_locks.wk`|18 ticks，2 完成，Det=1/Rec=1|0/0/0|锁环恢复|
|`tests/paging_deadlock.wk`|40 ticks，2 完成，Det=1/Rec=1|0/0/0|缺页与锁交叉|
|`tests/blocks.wk`|5 ticks，1 完成|0/0/0|第三次空间不足告警符合预期|
|`tests/disk_io.wk`|36 ticks，4 完成|0/0/0|动态策略回归|
|`tests/irq_sparse.wk`|38 ticks，1 完成|0/0/0|单盘稀疏保持窗口 0|
|`tests/irq_dual.wk`|77 ticks，2 完成|0/0/0|双盘短任务重配 8 周期|

## 3. 死锁发现与资源回收演示

`tests/deadlock_demo.cpp` 直接实例化实际 `DeviceManager`，构造 PID 2 与 PID 3 的双锁等待环，输出：

~~~text
deadlock_found=1
cycle_pids=2,3
blocked_callbacks=2
victim_pid=3
deadlock_after_recovery=0
held_locks_after_victim=2
wakeup_callbacks=1
held_locks_after_all_exit=0
PASS: deadlock cycle detected, victim recovered, locks released
~~~

演示验证顺序：

1. PID 2 持有锁 0 等待锁 1，PID 3 持有锁 1 等待锁 0，三色 DFS 找到环 `2,3`；
2. 按最大 PID 选择 victim=3，调用 `ReleaseAllForProcess(3)`；
3. PID 3 从锁 0 等待队列移除，锁 1 移交给 PID 2 并只唤醒一次；
4. 再次检测无环，PID 2 退出后持有锁数量归零；
5. 整个演示无重复唤醒、无残留锁。

在真实内核中，W1 与 `device_locks.wk` 的 `DeadlocksDetected=1 / DeadlocksRecovered=1`、零泄漏，说明演示路径与内核实际恢复路径一致。

## 4. 单元测试与代码走查

- `device_manager_test.exe`：假脱机容量/补位、独占 FIFO、锁去重/移交、等待环、无环图和退出幂等清理全部通过；
- `deadlock_demo.exe`：死锁环、victim、移交和归零全部通过；
- `memory_paging_test.exe`：LRU、改进 CLOCK、脏页写回、PID 隔离和清理通过；
- `disk_queue_test.exe`：FCFS/SSTF/SCAN/LOOK、折返和取消通过；
- `dev/DeviceManager.cpp` 的 TODO 已清零，源码保持 C++11；`kernel/Kernel.cpp` 在 `-Wall -Wextra -pedantic` 下无警告；
- 默认中断策略保持组长 PR #33 的组合：ASID 开启、双盘同时忙窗口 4、空闲 32 周期关闭；成员 D 的参数化默认值 4/32 不改变行为。

## 5. 结论、边界与答辩要点

- 成员 D 的设备、互斥锁、等待图检测、死锁恢复和退出清理在最新主线、W1/W3 与多个专项负载上全部通过，资源零泄漏。
- 需要记住的边界：W4 是公开参考，教师端 T1～T4 未运行；PR #35 已合入当前验收基线，本次结果已包含 B 的调度阈值改动。
- 答辩时重点解释：为什么 SPOOLing 返回 true、独占设备返回 false 且阻塞；为什么阻塞型指令 PC 只前进一次；为什么 `ReleaseAllForProcess` 必须幂等；为什么 WFG 用三色 DFS；为什么中断窗口 4 的收益要与唤醒延迟、重配成本一起权衡。

原始输出见 [raw.txt](raw.txt)，结构化数据见 [acceptance.csv](acceptance.csv)。个人 AM/PM 运行日志、Word 工作日志和个人报告保存在本地 `log/`，未提交。
