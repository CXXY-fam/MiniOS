#include "../kernel/Kernel.h"
#include "../hw_hal/hw_hal_loader.h"
#include <iostream>
using namespace minios;

// 记录回调时刻后，仍由原内核完成唤醒和退出，不改变调度过程。
struct TimedKernel : Kernel {
    int submit, first, last, end, wakes;
    TimedKernel() : Kernel(SystemConfig()), submit(-1), first(-1), last(-1), end(-1), wakes(0) {}
    void OnProcessBlocked(int pid, ProcessState reason) override {
        submit = GetCurrentTick();
        Kernel::OnProcessBlocked(pid, reason);
    }
    void OnProcessWakeup(int pid, bool boost) override {
        if (++wakes == 1) first = GetCurrentTick();
        last = GetCurrentTick();
        Kernel::OnProcessWakeup(pid, boost);
    }
    void OnProcessTerminated(int pid) override {
        end = GetCurrentTick();
        Kernel::OnProcessTerminated(pid);
    }
};

int main(int argc, char** argv) {
    // 每个窗口单独启动进程，避免上一轮硬件状态影响下一轮。
    if (argc != 2 || std::string(argv[1]).size() != 1) return 1;
    int w = argv[1][0] - '0';
    if (w < 0 || w > 8) return 1;
    if (!HwHal::IsReady()) return 1;
    ProgramSpec p;
    p.code.push_back(Instruction(OP_DISK_R, 0, 10));
    p.code.push_back(Instruction(OP_COMPUTE, 20));
    p.code.push_back(Instruction(OP_DISK_R, 0, 20));
    // 第二次读盘后的第一条指令是 EXIT，因此退出时刻就是恢复执行的时刻。
    p.code.push_back(Instruction(OP_EXIT));
    TimedKernel k;
    HwHal::Get().irq_set_coalesce(w);
    k.LoadPrograms(std::vector<ProgramSpec>(1, p));
    k.RunToCompletion(500);
    if (!k.IsFinished() || k.wakes != 2 || k.end < k.last) return 2;
    std::cout << w << "," << k.first << "," << k.submit << "," << k.last << "," << k.end
              << "," << k.end - k.last << "\n";
}
