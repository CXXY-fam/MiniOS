# 已确认的技术决策

2026-12-28

- 四人覆盖五个角色。组长负责 A 和 E，配置项仅允许单字母，填 A。
- 日常开发使用 CLion、CMake 和内置 MinGW。保留 Dev-C++ 工程以便按课程要求验收。主程序与探测分别构建，输出到根目录以匹配验收脚本。
- 源码保持 GBK，CLion 共享编码映射。内置 GCC 缺少 iconv，显式指定 GBK 转码会失败，沿用原始字节并验证中文输出。
- 只共享身份模板。CMake 仅在个人头文件缺失时复制模板，避免覆盖各自配置。
- 用户手动管理 Git。首次在 main 保存共同起点，随后按角色分支开发。

## 2026-12-28 · 成员 D 接口契约（待 A/B 联调复核）

- `DEV_REQ`、`LOCK`、`UNLOCK` 属于提交型阻塞指令：请求被接受并进入设备或锁等待队列后，进程被唤醒时应执行下一条指令，PC 只推进一次；不能把独占设备/满假脱机队列的阻塞返回 `false` 误当成可重执指令。
- 只有 `LOAD/STORE` 缺页换入采用“保留 PC、唤醒后重执原指令”的语义，D 模块不参与该重执路径。
- 设备或锁请求触发 `OnProcessBlocked` 后，`ProcessManager::DispatchNext` 可能已经切换当前进程；`Kernel::ExecuteOneCpuCycle` 末尾的 `OnClockTick` 需避免计到新调度进程，具体由 A/B 在 `Kernel.cpp` 与 `ProcessManager.cpp` 联调确认。
