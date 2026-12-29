# 当前进度

更新于 2026-12-29 · Day 2 上午

## 已完成

- C（#3）已配置本地身份，梳理 [W2 缺页流程](docs/INTERFACES.md#c-的-w2-缺页流程)。VS 2022 Debug 构建成功，W1、W2 已运行，基础自检 0/60。W2 跳过 13 条指令，未进入访存路径，见 [C01](EXPERIMENTS.md)。
- 私有仓库建立，5 个里程碑与 20 张任务卡已核对。组长工作副本已克隆，学生包已导入，原始目录保留。
- 组长本地身份已配置。CLion Debug 运行 W1，探测示例和自检脚本已运行。[基线结果](EXPERIMENTS.md)
- 首次提交为 72ef077。GitHub 已指派 A+E（Roxy0mo，#1、5、9、13、17）和 B（CXXY-fam，#2、6、10、14、18）。
- D（yatieasy）已接受 GitHub 邀请；已配置本地角色 D 身份、用 MinGW GCC 6.3 `-std=c++11` 编译运行初始工程，并完成 `dev/DeviceManager` 设备请求、锁等待、死锁检测与退出清理接口梳理，见 [设备与锁接口梳理](docs/DEVICE_LOCK_INTERFACES.md)。本地 W1/W2/W3 均退出码 0，初始框架分别跳过 10/13/12 条 TODO 指令；已在文档中标记阻塞指令 PC 推进和阻塞后 `OnClockTick` 计费两项需 A/B 联调的契约风险。

- #1 已梳理 13 条指令和时钟流程，见 [接口说明](docs/INTERFACES.md)。组长已接入磁盘块申请与释放，两套编译器通过五步测试，基础自检仍为 0/60，见 [E01](EXPERIMENTS.md)。已为内核分发、磁盘块管理和五步负载补充注释。重新编译后，五步输出与 E01 原始记录逐字节一致。提交 9fa0978 已经 #21 合入 main。

## Day 1 复核

- 本地及远端 main 均为 aac3b16，包含四人分支的第 1 天提交（#21～#24）。B 已提交进程生命周期与调度代码，独立运行及状态转换梳理见 #2 自报，完整联调尚未验证。
- 12 月 28 日 22:11 的 PM 原始记录中 W1～W4 分别跳过 10、13、12、118 条，泄漏计数均为 0。按自检规则基础 0/60，不能据此确认资源回收正确。Dev-C++ 5.11 仅验证了其自带编译器。
- 组长 AM、PM 原件齐全。阶段 ZIP 和工作日志 RAR 中的下午附件止于 14:03，未含晚间自检。教学平台提交情况未核实。

## Day 2 上午

- 组长已接入 DISK_R、DISK_W，补充 SSTF、扫描顺序、取消活动请求后的队列接续和 CPU 计时修正。当前实现 6/13 条指令。两套编译器通过独立测试，见 [E02](EXPERIMENTS.md)。W3 跳过 4 条设备请求，基础 0/60。代码尚未提交。
- D（#8）已实现 `dev/DeviceManager.cpp` 的独占/假脱机设备、8 把互斥锁、WFG 三色 DFS 死锁检测与 `ReleaseAllForProcess` 全量回收；已接入 `DEV_REQ`、`LOCK`、`UNLOCK`，并补接 `FORK/WAIT` 与死锁恢复入口。新增 `tests/device_manager.cpp` 和 `tests/device_locks.wk`，单元测试、W1、W3 均通过；`tools/accept.bat` 从 0/60 提升到 40/60，W1/W3 各得 20 分，泄漏均为 0，见 [E03](EXPERIMENTS.md)。#23 文档中的学号文本已脱敏。
- 上午日志已生成。没有代交教学平台或修改 GitHub 任务状态。

## 下一步

1. 核对教学平台附件及全员工作日志。GitHub #1、#2、#4 仍开放，#3 已关闭。保留原始日志供最终汇总。
2. 下午继续接入 LOAD、STORE 与 `OnSwapInComplete`，补全 C 的 `MemoryManager`，复测 W1～W4，并核对 W4 仍跳过的 64 条访存指令。
