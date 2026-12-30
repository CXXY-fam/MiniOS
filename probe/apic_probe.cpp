#include "../hw_hal/hw_hal_loader.h"
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <string>

namespace {

typedef minios::HwHalBinding Hardware;

struct IrqMeasurement {
    int window;
    int gap;
    int events;
    long long service_cycles;
    long long delivered;
    long long coalesced;
    long long switch_back;
    long long total_reconfig;
};

static IrqMeasurement MeasureSteady(Hardware& h, int window, int gap, int events) {
    h.irq_reset();
    h.irq_set_coalesce(0);
    h.irq_set_coalesce(window);

    IrqMeasurement result = {};
    result.window = window;
    result.gap = gap;
    result.events = events;
    for (int i = 1; i <= events; ++i) {
        result.service_cycles += h.irq_on_io_complete(i * gap);
    }

    result.switch_back = h.irq_set_coalesce_ex(0, events * gap + 1);
    HwIrqStats stats = {};
    h.irq_get_stats(&stats);
    result.delivered = stats.total_irqs_delivered;
    result.coalesced = stats.total_irqs_coalesced;
    result.total_reconfig = stats.total_reconf_cycles;
    return result;
}

static void PrintSteadyRow(const char* prefix, const IrqMeasurement& r) {
    std::cout << prefix << "," << r.window << "," << r.gap << "," << r.events << ","
              << r.service_cycles << "," << r.delivered << "," << r.coalesced << ","
              << r.switch_back << "," << r.total_reconfig << "\n";
}

static void ProbeBurst(Hardware& h) {
    std::cout << "\n[APIC burst] window,gap,events,service_cycles,delivered,coalesced,"
                 "switch_back,total_reconfig\n";
    // Keep the same window-major order and gaps as the group probe for comparison.
    for (int window = 0; window <= 8; ++window) {
        for (int gap = 1; gap <= 16; gap *= 16) {
            IrqMeasurement r = MeasureSteady(h, window, gap, 20);
            PrintSteadyRow("irq", r);
        }
    }
}

struct DynamicSpec {
    const char* name;
    int blocks[4];
    int block_count;
};

static void ProbeDynamicReconfigure(Hardware& h) {
    std::cout << "\n[APIC reconfig] mode,events,service_cycles,delivered,coalesced,"
                 "switch_cost,total_reconfig\n";

    IrqMeasurement steady0 = MeasureSteady(h, 0, 1, 20);
    IrqMeasurement steady4 = MeasureSteady(h, 4, 1, 20);
    IrqMeasurement steady6 = MeasureSteady(h, 6, 1, 20);
    std::cout << "reconfig,steady_0,20," << steady0.service_cycles << ","
              << steady0.delivered << "," << steady0.coalesced << "," << steady0.switch_back
              << "," << steady0.total_reconfig << "\n";
    std::cout << "reconfig,steady_4,20," << steady4.service_cycles << ","
              << steady4.delivered << "," << steady4.coalesced << "," << steady4.switch_back
              << "," << steady4.total_reconfig << "\n";
    std::cout << "reconfig,steady_6,20," << steady6.service_cycles << ","
              << steady6.delivered << "," << steady6.coalesced << "," << steady6.switch_back
              << "," << steady6.total_reconfig << "\n";

    DynamicSpec specs[] = {
        {"dynamic_0_4_2_6", {0, 4, 2, 6}, 4},
        {"dynamic_0_2_0_2", {0, 2, 0, 2}, 4}
    };
    for (size_t s = 0; s < sizeof(specs) / sizeof(specs[0]); ++s) {
        h.irq_reset();
        h.irq_set_coalesce(0);
        int current = 0;
        long long service = 0;
        long long switch_cost = 0;
        const int events = 20;
        const int block_size = 5;
        for (int i = 1; i <= events; ++i) {
            int block = (i - 1) / block_size;
            int target = (block < specs[s].block_count) ? specs[s].blocks[block] : 0;
            if (target != current) {
                switch_cost += h.irq_set_coalesce_ex(target, i);
                current = target;
            }
            service += h.irq_on_io_complete(i);
        }
        if (current != 0) {
            switch_cost += h.irq_set_coalesce_ex(0, events + 1);
        }
        HwIrqStats stats = {};
        h.irq_get_stats(&stats);
        std::cout << "reconfig," << specs[s].name << "," << events << "," << service << ","
                  << stats.total_irqs_delivered << "," << stats.total_irqs_coalesced << ","
                  << switch_cost << "," << stats.total_reconf_cycles << "\n";
    }
}

static void ProbeEventTrace(Hardware& h) {
    std::cout << "\n[APIC events] window,gap,event,submitted_cycle,service_return,"
                 "delivered,coalesced\n";
    const int windows[] = {0, 2, 4, 6, 8};
    const int gaps[] = {1, 16};
    for (size_t wi = 0; wi < sizeof(windows) / sizeof(windows[0]); ++wi) {
        for (size_t gi = 0; gi < sizeof(gaps) / sizeof(gaps[0]); ++gi) {
            h.irq_reset();
            h.irq_set_coalesce(0);
            h.irq_set_coalesce(windows[wi]);
            for (int event = 1; event <= 20; ++event) {
                int cycle = event * gaps[gi];
                int service = h.irq_on_io_complete(cycle);
                HwIrqStats stats = {};
                h.irq_get_stats(&stats);
                std::cout << "event," << windows[wi] << "," << gaps[gi] << "," << event << ","
                          << cycle << "," << service << "," << stats.total_irqs_delivered
                          << "," << stats.total_irqs_coalesced << "\n";
            }
            h.irq_set_coalesce_ex(0, 20 * gaps[gi] + 1);
        }
    }
}

static void ProbeCrossLayer(Hardware& h) {
    std::cout << "\n[APIC cross-layer] window,mem_cycles,disk0_done,disk1_done,"
                 "irq_service,delivered,coalesced,switch_back,total_reconfig\n";
    const int windows[] = {0, 2, 4, 6, 8};
    for (size_t i = 0; i < sizeof(windows) / sizeof(windows[0]); ++i) {
        int window = windows[i];
        h.mmu_reset();
        h.disk_reset(2);
        h.irq_reset();
        h.irq_set_coalesce(0);
        h.irq_set_coalesce(window);
        h.mmu_enable_asid(0);

        int left[2] = {0, 0};
        int done[2] = {0, 0};
        long long mem_cycles = 0;
        long long irq_service = 0;
        for (int tick = 0; tick < 256; ++tick) {
            for (int disk = 0; disk < 2; ++disk) {
                if (left[disk] == 0) {
                    left[disk] = h.probe_disk_step(disk, done[disk], done[disk] + 1, 1, 1);
                }
            }
            mem_cycles += h.probe_mem_step(2, tick % 8, tick % 8, 0);
            h.on_tick(tick, left[1] > 0);
            for (int disk = 0; disk < 2; ++disk) {
                if (left[disk] > 0 && --left[disk] == 0) {
                    ++done[disk];
                    irq_service += h.irq_on_io_complete(tick);
                }
            }
        }
        int switch_back = h.irq_set_coalesce_ex(0, 257);
        HwIrqStats stats = {};
        h.irq_get_stats(&stats);
        std::cout << "apic_mix," << window << "," << mem_cycles << "," << done[0] << ","
                  << done[1] << "," << irq_service << "," << stats.total_irqs_delivered << ","
                  << stats.total_irqs_coalesced << "," << switch_back << ","
                  << stats.total_reconf_cycles << "\n";
    }
}

} // namespace

int main(int argc, char** argv) {
    if (!minios::HwHal::IsReady()) return 1;
    Hardware& h = minios::HwHal::Get();
    std::cout << "=== MiniOS APIC interrupt probe ===\n";
    std::cout << "HAL ABI Version: " << h.get_abi_version() << "\n";

    ProbeBurst(h);
    ProbeDynamicReconfigure(h);
    ProbeCrossLayer(h);
    if (argc > 1 && std::strcmp(argv[1], "--events") == 0) {
        ProbeEventTrace(h);
    }
    return 0;
}