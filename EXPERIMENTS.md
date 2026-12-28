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

## C01 · 2026-12-28 下午 · 内存接口基线（#3）

`0fd6893`，Windows x64，CMake + VS 2022，MSVC 19.44 Debug。首次构建触发 `MemberConfig.h` 身份检查（C2338），补齐本地配置后构建成功。使用原始负载和默认策略，两次运行退出码均为 0。

|负载|周期|完成进程|平均周转|最大带权周转|跳过指令|页框/锁/磁盘块泄漏|
|---|---:|---:|---:|---:|---:|---|
|W1|25|3|21.00|23.00|10|0/0/0|
|W2|15|2|12.50|14.00|13|0/0/0|

`tools/accept.bat`：W1～W3 共 8 项失败，0/60；W4 跳过 118 条，未通过正确性校验。W2 访存、缺页、换入和换出均为 0，不能据此判定分页或回收正确。原始输出仅保存在本地 `log/` 下的 `w1_lifecycle_ipc.txt`、`w2_vm_swap.txt` 和 `C-accept.txt`。

单独链接原工程 `MemoryManager.obj`，新建 `MemoryManager(12288, 4096, REPL_CLOCK)`，模拟 W2 首次写入。`TryAccess(1, 100, true, page)` 得到页号 0、命中、访问 1 次、缺页 0 次；随后直接调用 `CompleteSwapIn(1, page, true)`，换入 0 次、占用 0 帧。预期首次缺页、完成后占用 1 帧，当前未通过。此检查不经过内核调度与磁盘回调，无整机性能数据。本地输出：`log/C-mem-check.txt`。

## E01 · 2026-12-28 上午 · 磁盘块接口

基于 72ef077 的工作区，修改 disk/DiskManager.cpp 和 kernel/Kernel.cpp。使用 CLion Debug 的 CMake 构建目录和 Dev-C++ 5.11 附带的 MinGW GCC 4.9.2（按 MiniOS.dev 所列 cpp 用 -std=c++11 命令行编译，未在该 IDE 按 F9）。两套程序均运行 [五步负载](tests/blocks.wk)，[复现步骤](docs/INTERFACES.md)。

- 两次均得到双盘空闲数 (58,64) → (59,64) → (59,64) → (59,60) → (64,64)。第 3 步空间不足，未改变分配状态。
- CLion 构建另测满盘、重复释放、越界、零数量、错误盘号、再分配和退出。9 步中 5 次预期拒绝，盘 0 最终空闲 64 块。
- tools/accept.bat 仍为 0/60。W1 跳过 10 条，W2 访存 0 次，W3 跳过 15 → 12 条，寻道量为 0。W4 跳过 120 → 118 条，未通过正确性检查。W3 空间得分依赖设备和读写检查通过。
- 本地原始输出在 log/day01-blocks/ 下的 clion.txt、dev.txt、bounds.txt、accept.txt，边界输入为 bounds.wk。未提交个人日志。

## E02 · 2026-12-28 下午 · 成员 D 初始工程与接口基线

环境：Windows，PowerShell；`C:\MinGw\bin\g++.exe` 6.3.0，参数 `-std=c++11 -static`。成员配置 `common/MemberConfig.h` 仅保存于本地，角色为 D，未纳入版本控制。

构建命令（工程根目录）：

~~~powershell
C:\MinGw\bin\g++.exe -std=c++11 -static -I. main.cpp common/KernelRuntime.cpp proc/PCB.cpp proc/ProcessManager.cpp mem/MemoryManager.cpp dev/DeviceManager.cpp disk/DiskManager.cpp kernel/WorkloadLoader.cpp kernel/Kernel.cpp -o MiniOS.exe
C:\MinGw\bin\g++.exe -std=c++11 -static -I. probe/hw_probe_demo.cpp -o hw_probe_demo.exe
~~~

两次构建退出码均为 0。`MiniOS.dev` 列出的 21 个工程单元与当前文件一致，C++ 编译参数为 `-std=c++11`，输出名为 `MiniOS.exe`。当前终端环境未检测到 Dev-C++ 5.11 与 CLion 图形界面，因此只完成命令行构建和工程文件兼容性核对，IDE 内 F9 运行待安装环境复核。

| 入口 | 退出码 | 初始框架实测 | 本地输出 |
|---|---:|---|---|
| `MiniOS.exe --workload workloads/w1_lifecycle_ipc.wk --trigger day01-d-w1` | 0 | 25 ticks，完成 3 个进程，跳过 10 条指令，泄漏 0/0/0 | `log/day01-d-w1-console.txt` |
| `MiniOS.exe --workload workloads/w2_vm_swap.wk --trigger day01-d-w2` | 0 | 15 ticks，完成 2 个进程，跳过 13 条指令，泄漏 0/0/0 | `log/day01-d-w2-console.txt` |
| `MiniOS.exe --workload workloads/w3_dev_disk.wk --trigger day01-d-w3` | 0 | 21 ticks，完成 4 个进程，跳过 12 条指令，泄漏 0/0/0 | `log/day01-d-w3-console.txt` |
| `hw_probe_demo.exe` | 0 | HAL ABI 202602；2 页工作集 TLB 命中 38、未命中 2 | `log/day01-d-probe-console.txt` |

KernelRuntime 已按本地身份生成 `log/rt_542413460105_20261228_PM.log`。个人配置、运行日志与 `.exe` 均为本地附件，未提交到 Git。上述跳过指令是初始 TODO 的预期结果，不能视为 D 模块功能通过；第 2 天实现 `DeviceManager` 后再由 W1～W3 与 `tools/accept.bat` 验证。

接口梳理形成 [设备与锁接口文档](docs/DEVICE_LOCK_INTERFACES.md)，并暴露出两项需在 #5/#6 联调确认的契约风险：阻塞型 `DEV_REQ/LOCK` 请求被接受后 PC 只能前进一次；`OnProcessBlocked` 已触发调度切换后，`ExecuteOneCpuCycle` 末尾无条件 `OnClockTick` 可能把时间片计到新进程。
