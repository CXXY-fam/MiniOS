#include "../hw_hal/hw_hal_loader.h"
#include <iostream>

// Independent replay of issue #10. The two processes use disjoint frames.
int main() {
    if (!minios::HwHal::IsReady()) return 1;
    minios::HwHalBinding& h = minios::HwHal::Get();
    std::cout << "quantum,asid,accesses,misses,total_cycles\n";
    for (int q = 2; q <= 32; q *= 2) {
        for (int enabled = 0; enabled <= 1; ++enabled) {
            h.mmu_reset();
            h.mmu_enable_asid(enabled);
            int total = 0;
            for (int i = 0; i < 800; ++i) {
                int pid = 2 + (i / q) % 2;
                if (i % q == 0) h.mmu_on_context_switch(pid);
                int page = i % 2;
                total += h.probe_mem_step(pid, page, (pid - 2) * 2 + page, 0);
            }
            HwMmuStats s = {};
            h.mmu_get_stats(&s);
            std::cout << q << "," << enabled << "," << s.tlb_hits + s.tlb_misses
                      << "," << s.tlb_misses << "," << total << "\n";
        }
    }
}
