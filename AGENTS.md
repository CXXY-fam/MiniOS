# MiniOS 协作规则

- 先读 PROGRESS.md 与 PLAN.md。用简体中文解释代码，按实际执行顺序举例，区分已实现、已运行和已通过。
- 优先修改负责模块。沿用 C++11、GBK 源码、原有回调和 HAL，文档用 UTF-8。同步维护 CMakeLists.txt 与 MiniOS.dev 的源文件清单。
- 保留原始 DLL、测试工具和工作负载。不得硬编码测试结果。修改后运行受影响负载，联调使用 tools/accept.bat。
- 个人头文件、运行日志、构建产物不得提交。保护未提交修改，Git 提交、推送、合并由用户在 CLion 手动完成。
- 实质进展更新 PROGRESS.md，决策与实验分别记入 DECISIONS.md 和 EXPERIMENTS.md。聊天持续记录按用户显式指定的 track-progress 规则执行。
