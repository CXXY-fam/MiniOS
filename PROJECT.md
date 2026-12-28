# 项目说明

基于课程提供的 MiniOS 学生包，在 Windows 上模拟统一物理时钟下的 13 条指令。目标为 W1～W3 60/60、资源零泄漏、修复三处预置缺陷，并用实测数据解释性能优化。

## 代码地图

从 main.cpp 进入，kernel/WorkloadLoader.cpp 读取 workloads/ 下的负载，kernel/Kernel.cpp 调度各子系统。common/Types.h 定义公共类型，common/KernelRuntime.cpp 提供运行支持。hw_hal/ 加载 bin/ 内的硬件库。probe/ 是独立探测程序。tools/ 提供自检和图形化分析，log/ 存放个人运行记录。

[分工与运行方法](README.md) · [接口](docs/INTERFACES.md) · [课程原始说明](docs/README-original.md)

## 验收

按任务书第 4～8 页执行。平时 20%，项目验收 50%，个人报告 30%。项目验收含基础 60 分、教师端 T1～T4 性能 30 分和现场答辩 10 分。W4 只能用作公开参考。
