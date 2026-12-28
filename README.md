# MiniOS 操作系统内核模拟与性能优化

[任务看板](https://github.com/Roxy0mo/MiniOS/issues) · [里程碑](https://github.com/Roxy0mo/MiniOS/milestones) · [每日分工](docs/tasks.csv) · [Git 入门](docs/GIT_GUIDE.md) · [团队规范](CONTRIBUTING.md)

**Day 1 · 初始框架**　CLion 已运行 W1。原始框架的 W1～W3 为 0/60，待补全各子系统。查看[当前进度](PROGRESS.md)和[实验台账](EXPERIMENTS.md)。

## Windows 快速开始

1. 用 CLion 打开包含 CMakeLists.txt 的根目录，选择 Debug 和内置 MinGW。若显示 Project is not configured，打开 CMakeLists.txt，点 Fix → Load CMake Project。
2. CMake 首次配置会从 common/MemberConfig.example.h 生成个人文件 common/MemberConfig.h。仅在个人文件填写学号、姓名和一个角色字母。组长填 A。重新拷贝后再次检查。
3. 选择 **MiniOS W1**，按 Shift+F10。看到 WORKLOAD SUMMARY 说明负载已运行，检查 WARN 中跳过的指令数。
4. 编译后双击 tools/accept.bat（Python 3.7+），核对 W1～W3 的得分与资源泄漏。W4 仅供参考。运行 hw_probe_demo 可查看探测示例。工作目录均为项目根目录。
5. 用 Dev-C++ 复核时，先确认个人头文件已存在，必要时复制模板并改名，再打开 MiniOS.dev 按 F9。

## 分工

|角色|负责内容|主要目录|
|---|---|---|
|A + E 组长|时钟、指令分发、探测整合、磁盘调度与空间管理|kernel、probe、disk|
|B|进程生命周期、调度与防饥饿|proc|
|C|请求分页、置换与换入换出|mem|
|D|设备、互斥锁、死锁检测与回收|dev|

[项目说明](PROJECT.md) · [五天计划](PLAN.md) · [接口说明](docs/INTERFACES.md) · [技术决策](DECISIONS.md) · [原始说明](docs/README-original.md)

每人每天独立填写工作日志，每半天向教学平台上传本人 log/ 运行附件。最终由组长汇总附件，各自独立提交报告。
