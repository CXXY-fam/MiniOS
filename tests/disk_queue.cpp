#include "../disk/DiskManager.h"
#include <cassert>
#include <iostream>
using namespace minios;

// 单独验证出队顺序，不加载硬件库。实际响应时间由 MiniOS.exe 运行负载测量。
static int finish(HardDisk& disk) {
    DiskRequest done;
    for (int i = 0; i < 100; ++i) {
        if (disk.StepTick(done)) return done.pid;
    }
    assert(false && "request stuck");
    return -1;
}

static void checkOrder(DiskSchedPolicy policy, std::vector<int> expected) {
    HardDisk disk(0, policy);
    // PID 从 2 开始。磁头到达 50 时，40 和 60 距离相同，SSTF 应优先选择先到的 40。
    int pid = 2;
    for (int track : {50, 40, 80, 60, 20, 60})
        disk.SubmitRequest(DiskRequest(pid++, track));
    for (int id : expected) assert(finish(disk) == id);
    assert(disk.IsIdle() && disk.GetQueueLength() == 0);
}

int main() {
    // 一个远请求与一串近请求竞争。第 8 个请求完成后应优先处理远请求。
    HardDisk busy(0, DISK_SSTF);
    busy.SubmitRequest(DiskRequest(2, 0));
    busy.SubmitRequest(DiskRequest(3, 190));
    for (int pid = 4; pid <= 14; ++pid)
        busy.SubmitRequest(DiskRequest(pid, 1));
    assert(finish(busy) == 2);
    for (int pid = 4; pid <= 10; ++pid) assert(finish(busy) == pid);
    assert(finish(busy) == 3);
    for (int pid = 11; pid <= 14; ++pid) assert(finish(busy) == pid);
    assert(busy.IsIdle());


    checkOrder(DISK_FCFS, {2, 3, 4, 5, 6, 7});
    checkOrder(DISK_SSTF, {2, 3, 5, 7, 4, 6});
    checkOrder(DISK_SCAN, {2, 5, 7, 4, 3, 6});
    checkOrder(DISK_LOOK, {2, 5, 7, 4, 3, 6});

    HardDisk disk(0, DISK_SCAN);
    disk.SubmitRequest(DiskRequest(2, 80));
    disk.SubmitRequest(DiskRequest(3, 50));
    assert(finish(disk) == 2);
    // 从 80 向下到 50 后，继续服务 30，再折返到 70。
    disk.SubmitRequest(DiskRequest(4, 70));
    disk.SubmitRequest(DiskRequest(5, 30));
    for (int id : {3, 5, 4}) assert(finish(disk) == id);

    // 取消 PID 6 的在途与排队请求后，PID 7 必须能够完成。
    disk.SubmitRequest(DiskRequest(6, 90));
    disk.SubmitRequest(DiskRequest(6, 95));
    disk.SubmitRequest(DiskRequest(7, 100));
    disk.RemoveProcess(6);
    assert(finish(disk) == 7);
    assert(disk.IsIdle() && disk.GetCompletedCount() == 5);
    std::cout << "PASS: FCFS, SSTF, SCAN/LOOK order, reversal, cancellation\n";
}
