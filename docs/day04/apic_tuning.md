# 第四天：动态中断策略复核与参数调优（成员 D，#16）

完成时间：2026-12-31  
基线：`main 32f3414`（组长 PR #33：ASID 开启；双盘同时忙开启窗口 4；磁盘连续空闲 32 周期关闭）  
环境：Windows，MinGW GCC 6.3，C++11，`-static`

## 1. 本分支的改动

组长 PR #33 已经实现了第四天的主要中断优化。本分支不改写该策略，只做两项补充：

1. 在 `kernel/Kernel.cpp` 增加可复现的编译开关 `MINIOS_IRQ_DYNAMIC_WINDOW`（默认 4）和 `MINIOS_IRQ_QUIET_TICKS`（默认 32），默认值与组长策略完全一致；
2. 对空闲关闭阈值和动态窗口做系统消融，复查稀疏等待、短双盘、disk_io 及死锁恢复。

默认行为保持不变：没有传入 `-D` 时仍是 ASID 开启、双盘忙窗口 4、空闲 32 周期关闭。

## 2. 空闲关闭阈值消融

固定动态窗口 4、ASID 和其他参数，只改变 `MINIOS_IRQ_QUIET_TICKS`。`irq_reconf` 已计入 IRQ 周期。

|空闲阈值|W4 总周期|平均周转|最大带权周转|IRQ 周期|重配周期|参考分|
|---:|---:|---:|---:|---:|---:|---:|
|4|556|163.39|26.41|313|68|96|
|8|519|136.39|20.94|274|44|100|
|16|490|138.61|19.76|242|12|100|
|24|478|131.17|16.59|234|4|100|
|**32**|**478**|**131.17**|**16.59**|**234**|**4**|**100**|
|48|478|131.17|16.59|234|4|100|
|64|478|131.17|16.59|234|4|100|
|96|478|131.17|16.59|234|4|100|

阈值 4/8/16 会在 W4 中产生更多 0↔4 重配，周期反而变差；24～96 区间 W4 完全一致，说明 24 是该负载下的下限平台，32 位于平台内且保留一定滞回余量。q=16/24/32 的独立负载结果均为：

- `irq_sparse.wk`：38 周期，零泄漏；
- `irq_dual.wk`：77 周期，零泄漏；
- `disk_io.wk`：36 周期，零泄漏。

因此 **保留组长默认 quiet=32**，不为了表面上的“更早关闭”改成 24 以下。

## 3. 动态窗口消融

固定 ASID、空闲阈值 32，只改变双盘忙时开启的 `MINIOS_IRQ_DYNAMIC_WINDOW`：

|窗口|W4 总周期|平均周转|最大带权周转|IRQ 周期|稀疏|短双盘|disk_io|
|---:|---:|---:|---:|---:|---:|---:|---:|
|2|478|137.56|20.94|239|38|77|32|
|3|504|135.67|16.96|249|38|77|34|
|**4**|**478**|**131.17**|**16.59**|**234**|**38**|**77**|**36**|
|5|462|131.50|16.41|209|38|77|42|
|6|633|155.56|21.92|318|38|81|50|

窗口 5 的 W4 总周期和最大带权周转略低，但平均周转略高于窗口 4，`disk_io` 从 36 增至 42，稀疏等待也更差；窗口 2 可以改善 `disk_io` 到 32，但 W4 平均周转和最大带权周转明显退化；窗口 6 退化最大。综合公开 W4 与独立负载，**窗口 4 是当前策略的平衡点**。

## 4. 等待与死锁回归

D03 的独立 `tests/apic_wait.cpp` 给出窗口 0/4/6/8 的阻塞到唤醒为 3/7/13/19 周期、唤醒到执行为 5/5/7/7。动态策略只在双盘同时忙时开启窗口 4，因此像 `irq_sparse.wk` 这样的单盘稀疏负载保持窗口 0 的 38 周期等待路径；固定窗口 4 则会增加到 46 周期。

在最终默认动态策略（ASID + 双盘活动窗口 4 + 空闲 32 关闭）下：

- `tools/accept.py`：W1/W2/W3 **60/60**、全部零泄漏；W4 **478 周期、平均周转 131.17、最大带权周转 16.59、IRQ 234、参考分 100/100**；
- W1：死锁检测 1、恢复 1；
- `tests/device_locks.wk`：18 周期，Det=1/Rec=1，泄漏 0/0/0；
- `tests/paging_deadlock.wk`：40 周期，缺页 2 次、换入 2 次，Det=1/Rec=1，泄漏 0/0/0。

## 5. 结论与复现

- 维持组长 PR #33 的默认值：**ASID 开启、ASID 与双盘联动窗口 4、空闲 32 周期关闭**；本分支不改变默认性能路径，只暴露参数以便后续教师端 T1～T4 重新调优。
- 若后续硬件工况出现不同结论，可以保持同一 `tools/accept.py` 和独立负载，修改编译宏重跑，不需要改源代码。不能只看 W4 单项平均周转，也不能忽略稀疏/短双盘和 `disk_io` 的退化。
- 本机原始数据见 [quiet_tuning.csv](quiet_tuning.csv)、[window_tuning.csv](window_tuning.csv) 和 [tuning_raw.txt](tuning_raw.txt)；个人 AM/PM 日志与 Word 报告保留在本地 `log/`，未提交。

复现命令（N、Q 分别替换为窗口和空闲阈值）：

~~~powershell
$define1 = "-DMINIOS_IRQ_DYNAMIC_WINDOW=$N"
$define2 = "-DMINIOS_IRQ_QUIET_TICKS=$Q"
C:\MinGW\bin\g++.exe -std=c++11 -static $define1 $define2 -I. main.cpp common\KernelRuntime.cpp proc\PCB.cpp proc\ProcessManager.cpp mem\MemoryManager.cpp dev\DeviceManager.cpp disk\DiskManager.cpp kernel\WorkloadLoader.cpp kernel\Kernel.cpp -o MiniOS.exe
.\tools\accept.bat
.\MiniOS.exe --workload tests\irq_sparse.wk
.\MiniOS.exe --workload tests\irq_dual.wk
.\MiniOS.exe --workload tests\disk_io.wk
~~~