#include "../kernel/Kernel.h"
#include "../hw_hal/hw_hal_loader.h"
#include <iostream>

using namespace minios;

struct TimedKernel : Kernel {
    int first_wake;
    int second_block;
    int second_wake;
    int exit_tick;
    int wakes;

    TimedKernel()
        : Kernel(SystemConfig()), first_wake(-1), second_block(-1),
          second_wake(-1), exit_tick(-1), wakes(0) {}

    virtual void OnProcessBlocked(int pid, ProcessState reason) {
        second_block = GetCurrentTick();
        Kernel::OnProcessBlocked(pid, reason);
    }

    virtual void OnProcessWakeup(int pid, bool io_boost) {
        ++wakes;
        if (wakes == 1) first_wake = GetCurrentTick();
        second_wake = GetCurrentTick();
        Kernel::OnProcessWakeup(pid, io_boost);
    }

    virtual void OnProcessTerminated(int pid) {
        exit_tick = GetCurrentTick();
        Kernel::OnProcessTerminated(pid);
    }
};

int main(int argc, char** argv) {
    if (argc != 2 || argv[1][0] < '0' || argv[1][0] > '8' || argv[1][1] != '\0') return 1;
    int window = argv[1][0] - '0';
    if (!HwHal::IsReady()) return 1;

    ProgramSpec spec;
    spec.code.push_back(Instruction(OP_DISK_R, 0, 10));
    spec.code.push_back(Instruction(OP_COMPUTE, 20));
    spec.code.push_back(Instruction(OP_DISK_R, 0, 20));
    spec.code.push_back(Instruction(OP_EXIT));

    TimedKernel kernel;
    HwHal::Get().irq_set_coalesce(window);
    kernel.LoadPrograms(std::vector<ProgramSpec>(1, spec));
    kernel.RunToCompletion(500);
    if (!kernel.IsFinished() || kernel.wakes != 2 || kernel.exit_tick < kernel.second_wake) return 2;

    std::cout << window << "," << kernel.first_wake << "," << kernel.second_block << ","
              << kernel.second_wake << "," << kernel.exit_tick << ","
              << kernel.second_wake - kernel.second_block << ","
              << kernel.exit_tick - kernel.second_wake << "\n";
    return 0;
}