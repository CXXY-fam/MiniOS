#include "../mem/MemoryManager.h"
#include <cstdlib>
#include <iostream>
using namespace minios;

static const unsigned int PAGE = 4096;

static void check(bool ok, const char* message) {
    if (!ok) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

// Model a fault, its disk callback, and the retry of the same instruction.
static void fault(MemoryManager& m, int pid, int page, bool write = false) {
    int actual = -1;
    unsigned int addr = page * PAGE + PAGE - 1;
    check(!m.TryAccess(pid, addr, write, actual), "expected a fault");
    check(actual == page, "page number at last byte");
    m.CompleteSwapIn(pid, actual, write);
    check(m.TryAccess(pid, addr, write, actual), "retry must hit");
}

static void checkLRU() {
    MemoryManager m(2 * PAGE, PAGE, REPL_LRU);
    int page;
    fault(m, 2, 0);
    fault(m, 2, 1);
    check(m.TryAccess(2, 0, false, page), "refresh page 0");
    fault(m, 2, 2);
    check(m.TryAccess(2, 0, false, page), "LRU evicted refreshed page");
    check(!m.TryAccess(2, PAGE, false, page), "LRU retained oldest page");
}

static void checkClock() {
    MemoryManager m(3 * PAGE, PAGE, REPL_CLOCK);
    int page;
    fault(m, 2, 0, true);
    fault(m, 2, 1);
    fault(m, 2, 2);
    fault(m, 2, 3);
    check(m.GetSwapOutCount() == 0, "CLOCK should prefer a clean page");
    check(m.TryAccess(2, 0, false, page), "dirty page lost");
    check(!m.TryAccess(2, PAGE, false, page), "first clean page not replaced");

    // After a full sweep, pages 1 and 2 have lost their reference bits.
    MemoryManager clean(3 * PAGE, PAGE, REPL_CLOCK);
    for (int i = 0; i < 4; ++i) fault(clean, 2, i);
    check(clean.TryAccess(2, PAGE, false, page), "refresh page 1");
    fault(clean, 2, 4);
    check(clean.TryAccess(2, PAGE, false, page), "CLOCK ignored second chance");
    check(!clean.TryAccess(2, 2 * PAGE, false, page), "CLOCK retained cold page");
}

static void checkWriteback(PageReplPolicy policy) {
    MemoryManager m(PAGE, PAGE, policy);
    int page;
    fault(m, 2, 0);
    check(m.TryAccess(2, 0, true, page), "store to resident page");
    check(m.TryAccess(2, 1, false, page), "load after store");
    fault(m, 2, 1);
    check(m.GetSwapOutCount() == 1, "dirty victim not written back once");
    fault(m, 2, 0);
    fault(m, 2, 1);
    check(m.GetSwapOutCount() == 1, "clean reload written back again");
    check(m.GetPageFaultCount() == 4 && m.GetSwapInCount() == 4, "fault counters");
}

static void checkCleanup(PageReplPolicy policy) {
    MemoryManager m(2 * PAGE, PAGE, policy);
    int page;
    fault(m, 2, 0, true);
    m.CompleteSwapIn(2, 0, true);
    check(m.CountUsedFrames() == 1 && m.GetSwapInCount() == 1, "duplicate completion");
    fault(m, 3, 0);
    m.FreeProcessMemory(2);
    check(m.CountUsedFrames() == 1 && m.GetSwapOutCount() == 0, "exit cleanup");
    check(m.TryAccess(3, 0, false, page), "exit invalidated another PID");
    fault(m, 2, 0);
    m.FreeProcessMemory(3);
    m.FreeProcessMemory(2);
    check(m.CountUsedFrames() == 0, "leaked frame");
    check(!m.TryAccess(2, PAGE, false, page), "new pending fault");
    m.FreeProcessMemory(2);
    m.CompleteSwapIn(2, page, false);
    check(m.CountUsedFrames() == 0, "late callback after exit");
}

int main() {
    checkLRU();
    checkClock();
    for (PageReplPolicy policy : {REPL_LRU, REPL_CLOCK}) {
        checkWriteback(policy);
        checkCleanup(policy);
    }
    std::cout << "PASS: LRU, enhanced CLOCK, dirty writeback, PID isolation and cleanup\n";
    return 0;
}
