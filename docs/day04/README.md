# 组长性能对照 · #13

原定第四天的 A+E 工作在 12 月 30 日下午提前完成。基线为 492476c，测试环境为 Windows、CLion MinGW、学生版 HAL。表内均为本地实测。

## 为什么选择动态窗口

[完整 23 组结果](results.csv) 中 base 是 W1～W3 功能分，score 为 accept.bat 的 W4 参考分。总时间和平均周转按模拟周期计，最大带权周转为倍数，tlb_miss 为百分数。irq_reconf 已包含在 irq_cyc 内。

|W4 方案|总周期|平均周转|最大带权周转|参考分|
|---|---:|---:|---:|---:|
|原版|682|187.22|23.96|72|
|FCFS|686|187.17|24.15|71|
|SSTF / SCAN|682|187.22|23.96|72|
|只开 ASID|516|155.06|25.00|100|
|ASID 与固定窗口 4|438|121.67|15.12|100|
|ASID 与动态窗口|478|131.17|16.59|100|

单开 ASID 虽然参考分已满，但最慢进程的相对等待变差。固定窗口在 W4 最快，却让单盘零散请求多等。内核保留负载的磁盘调度选择，用 ASID 保留各进程快表映射。仅当盘 0 和盘 1 同时忙碌时开启窗口 4，全部磁盘空闲 32 周期后关闭。阈值是本次试用值，未证明最优。

|独立负载（周期）|原版|ASID 与固定 4|ASID 与动态窗口|
|---|---:|---:|---:|
|irq_sparse.wk|38|46|38|
|irq_dual.wk|73|77|77|
|disk_io.wk|29|40|36|

短双盘任务仍慢于原版。irq_dual 的重配支出共 8 周期，已计入总时间。后续应检验更长的并发队列及不同硬件条件。

## 复测方式

Windows PowerShell，在已配置 CLion 工具链、个人头文件和 CMake Debug 的项目根目录执行。每次调用程序都独立启动。

~~~powershell
cmake --build cmake-build-debug --target MiniOS
.\tools\accept.bat
.\MiniOS.exe --case 0
.\MiniOS.exe --workload tests/irq_sparse.wk
.\MiniOS.exe --workload tests/irq_dual.wk
.\MiniOS.exe --workload tests/disk_io.wk
~~~

在 492476c 的独立副本中逐项改动并重编。baseline 使用原参数，asid 启用 mmu_enable_asid，irq2/irq4 指初始固定窗口。fcfs、sstf、scan 固定磁盘策略，lru、clock 固定置换策略。q1、q4 分别把 RR 和首级时间片改为 1、4，后两级依次翻倍。idleSSD 在 1 号盘空闲时把换页请求送往该盘，busyHDD 还要求 0 号盘忙，shorter 根据排队长度选择。组合名中 swap 表示 busyHDD，combined 表示 ASID、固定 4 与 busyHDD，后缀 q4 叠加时间片变更。adaptive_clean 和 adaptive_asid 分别对应动态方案关闭和开启 ASID。仅保留最终内核方案，其他参数试验均在副本完成。

命令行按 40%、40%、20% 加权总时间、平均周转与最大带权周转相对教材值 624、188.50、45.33 的改善率，得到 34.2%。Studio 按 50%、30%、20% 得到 33.5%。两者原始数据相同，本地总时间相对 682 周期的降幅为 29.9%。教师端未评测。
