#include "../dev/DeviceManager.h"
#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

using namespace minios;

class DemoCallbacks : public IKernelCallbacks {
public:
    int blocked;
    int woken;
    DemoCallbacks() : blocked(0), woken(0) {}
    virtual void OnProcessTerminated(int) {}
    virtual void OnProcessBlocked(int, ProcessState) { ++blocked; }
    virtual void OnProcessWakeup(int, bool) { ++woken; }
    virtual void OnSwapInComplete(int, int, bool) {}
    virtual int GetCurrentTick() const { return 0; }
    virtual void OnHardwareIrqCycles(int) {}
};

static void PrintCycle(const std::vector<int>& cycle) {
    std::cout << "cycle_pids=";
    for (size_t i = 0; i < cycle.size(); ++i) {
        if (i) std::cout << ",";
        std::cout << cycle[i];
    }
    std::cout << "\n";
}

int main() {
    DemoCallbacks callbacks;
    DeviceManager manager(&callbacks);

    manager.AcquireResource(2, 0);
    manager.AcquireResource(3, 1);
    manager.AcquireResource(2, 1);
    manager.AcquireResource(3, 0);

    std::vector<int> cycle;
    bool found = manager.DetectDeadlock(cycle);
    std::cout << "deadlock_found=" << (found ? 1 : 0) << "\n";
    PrintCycle(cycle);
    std::cout << "blocked_callbacks=" << callbacks.blocked << "\n";

    int victim = -1;
    for (size_t i = 0; i < cycle.size(); ++i) victim = std::max(victim, cycle[i]);
    std::cout << "victim_pid=" << victim << "\n";
    manager.ReleaseAllForProcess(victim);

    std::vector<int> after;
    bool still = manager.DetectDeadlock(after);
    std::cout << "deadlock_after_recovery=" << (still ? 1 : 0) << "\n";
    std::cout << "held_locks_after_victim=" << manager.CountHeldLocks() << "\n";
    std::cout << "wakeup_callbacks=" << callbacks.woken << "\n";

    manager.ReleaseAllForProcess(victim == 2 ? 3 : 2);
    std::cout << "held_locks_after_all_exit=" << manager.CountHeldLocks() << "\n";

    bool ok = found && !still && callbacks.blocked == 2 && callbacks.woken == 1 &&
              manager.CountHeldLocks() == 0;
    std::cout << (ok ? "PASS: deadlock cycle detected, victim recovered, locks released\n"
                     : "FAIL: deadlock demo invariant failed\n");
    return ok ? 0 : 1;
}