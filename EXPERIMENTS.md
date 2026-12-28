# 实验台账

## E00 · 2026-12-28 上午 · 原始框架基线

Windows，CLion 2025.2.3，CMake 4.0.2，Ninja 1.12.1，MinGW GCC 13.1.0，Debug、C++11。输入为原始 workloads/ 和内置 case 0，使用课程硬件库，未修改算法。

|入口|结果|本地原始输出（GBK）|
|---|---|---|
|MiniOS.exe --workload workloads/w1_lifecycle_ipc.wk|25 周期，完成 3 个进程，跳过 10 条指令。另在 CLion 运行 MiniOS W1，退出码 0|log/day01-w1.txt|
|tools/accept.bat|W1～W3 共 8 项失败，0/60。W2 访存 0 次，W3 跳过 15 条。W4 跳过 120 条，正确性失败，0/100|log/day01-accept.txt|
|hw_probe_demo.exe|示例运行成功，HAL ABI 202602。2 页工作集 TLB 命中 38 次、未命中 2 次|log/day01-probe.txt|

本地运行附件匹配 log/rt_*_20261228_AM.log，未上传。跳过指令时不能据此认定资源管理正确或比较性能。示例不能替代 E1 扩展实验。

后续每次记录版本、输入、策略参数、总完成时间、平均周转时间、最大带权周转时间、泄漏和原始输出路径。每次仅改变一项策略，再测组合。

## E01 · 2026-12-28 上午 · 磁盘块接口

基于 72ef077 的工作区，修改 disk/DiskManager.cpp 和 kernel/Kernel.cpp。使用 CLion Debug 的 CMake 构建目录和 Dev-C++ 5.11 附带的 MinGW GCC 4.9.2（按 MiniOS.dev 所列 cpp 用 -std=c++11 命令行编译，未在该 IDE 按 F9）。两套程序均运行 [五步负载](tests/blocks.wk)，[复现步骤](docs/INTERFACES.md)。

- 两次均得到双盘空闲数 (58,64) → (59,64) → (59,64) → (59,60) → (64,64)。第 3 步空间不足，未改变分配状态。
- CLion 构建另测满盘、重复释放、越界、零数量、错误盘号、再分配和退出。9 步中 5 次预期拒绝，盘 0 最终空闲 64 块。
- tools/accept.bat 仍为 0/60。W1 跳过 10 条，W2 访存 0 次，W3 跳过 15 → 12 条，寻道量为 0。W4 跳过 120 → 118 条，未通过正确性检查。W3 空间得分依赖设备和读写检查通过。
- 本地原始输出在 log/day01-blocks/ 下的 clion.txt、dev.txt、bounds.txt、accept.txt，边界输入为 bounds.wk。未提交个人日志。
