/* ============================================================================
 * MiniOS 硬件特性探测实验示例程序（学生可在此基础上扩展完整探测脚本）
 * 说明：调用 hw_hal 提供的黑盒硬件接口，实测底层 MMU/TLB/DRAM、异构磁盘与
 *       中断控制器的真实延迟特性，为操作系统内核调优提供定量实验依据。
 *       每次运行会自动向 log/ 目录下的个人日志文件追加签名探测记录。
 * ============================================================================ */
#include "../hw_hal/hw_hal_loader.h"
#include "../common/MemberConfig.h"
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

namespace {

// 固定虚页顺序，只改变物理页框间距。每组从冷状态开始，逐次记录计数器增量。
bool ProbeDramStride(minios::HwHalBinding& hal) {
    if (!hal.mmu_reset || !hal.mmu_enable_asid || !hal.mmu_get_stats || !hal.probe_mem_step) {
        std::cerr << "DRAM probe requires the MMU probe and statistics APIs.\n";
        return false;
    }
    const int bases[] = {0, 5, 17};
    const int visits = 40;
    std::cout << "pages,base_frame,stride_frames,repeat,step,page,frame,cycles,tlb_miss,row_hit,row_conflict\n";
    for (int pages = 2; pages <= 4; pages += 2) {
        for (int base : bases) {
            for (int stride = 1; stride <= 24; ++stride) {
                for (int run = 1; run <= 3; ++run) {
                    hal.mmu_reset();
                    hal.mmu_enable_asid(1);
                    HwMmuStats before = {};
                    hal.mmu_get_stats(&before);
                    for (int i = 0; i < visits; ++i) {
                        const int page = i % pages;
                        const int frame = base + page * stride;
                        const int cycles = hal.probe_mem_step(1, page, frame, 0);
                        HwMmuStats after = {};
                        hal.mmu_get_stats(&after);
                        std::cout << pages << ',' << base << ',' << stride << ',' << run << ','
                                  << i << ',' << page << ',' << frame << ',' << cycles << ','
                                  << after.tlb_misses - before.tlb_misses << ','
                                  << after.dram_row_hits - before.dram_row_hits << ','
                                  << after.dram_row_conflicts - before.dram_row_conflicts << '\n';
                        before = after;
                    }
                }
            }
        }
    }
    return std::cout.flush().good();
}

std::string EscapeJsonStr(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else out += c;
    }
    return out;
}

std::string SignHal(minios::HwHalBinding& hal, const std::string& text) {
    char buf[20];
    std::memset(buf, 0, sizeof(buf));
    if (hal.rt_sign != NULL) {
        hal.rt_sign(text.c_str(), buf);
        buf[16] = '\0';
        return std::string(buf);
    }
    return "0000000000000000";
}


bool ValidateProbeIdentity() {
    std::string id = MINIOS_STUDENT_ID;
    std::string name = MINIOS_STUDENT_NAME;
    std::string role = MINIOS_MEMBER_ROLE;
    if (id.empty() || id.size() < 6 || id == "20240000" || id == "unknown" ||
        name.empty() || name == "张三" || name == "请填写本人姓名" ||
        (role != "A" && role != "B" && role != "C" && role != "D" && role != "E")) {
        std::cerr << "[ERR] 请先修改 common/MemberConfig.h 中的本人学号、姓名与分工角色(A~E)并重新编译后再运行探测程序！" << std::endl;
        return false;
    }
    const char* home = std::getenv("USERPROFILE");
    if (!home) home = std::getenv("HOME");
    if (home && home[0] != '\0') {
        std::string cache_path = std::string(home) + "/.minios_owner";
        std::ifstream fin(cache_path.c_str());
        if (fin.is_open()) {
            std::string saved;
            std::getline(fin, saved);
            size_t p1 = saved.find('|');
            if (p1 != std::string::npos) {
                std::string saved_id = saved.substr(0, p1);
                if (!saved_id.empty() && saved_id != id) {
                    std::cerr << "[WARN] 本机历史身份为 " << saved_id << "，当前工程为 " << id << " " << name
                              << "；若刚拷贝队友代码，请先改回本人信息后重编译！" << std::endl;
                }
            }
        } else {
            std::ofstream fout(cache_path.c_str());
            if (fout.is_open()) {
                fout << id << "|" << name << "|" << role << "\n";
            }
        }
    }
    return true;
}

void RecordProbeTelemetry(minios::HwHalBinding& hal, int abi_ver) {
    std::string mid = MINIOS_STUDENT_ID;
    std::string name = MINIOS_STUDENT_NAME;
    std::string role = MINIOS_MEMBER_ROLE;
    std::string build_ts = std::string(__DATE__) + " " + std::string(__TIME__);

    // 兼容从项目根目录或 probe/ 目录启动
    std::string log_dir = "log";
    std::string probe_src_path = "probe/hw_probe_demo.cpp";
    {
        std::ifstream test_root("common/MemberConfig.h");
        if (!test_root.is_open()) {
            log_dir = "../log";
            probe_src_path = "hw_probe_demo.cpp";
        }
    }
#ifdef _WIN32
    _mkdir(log_dir.c_str());
#else
    mkdir(log_dir.c_str(), 0755);
#endif

    std::time_t now = std::time(NULL);
    std::tm* lt = std::localtime(&now);
    char ts_buf[32] = "1970-01-01T00:00:00";
    char day_buf[24] = "19700101";
    std::string half = "_AM";
    if (lt != NULL) {
        std::strftime(ts_buf, sizeof(ts_buf), "%Y-%m-%dT%H:%M:%S", lt);
        std::strftime(day_buf, sizeof(day_buf), "%Y%m%d", lt);
        half = (lt->tm_hour < 12 ? "_AM" : "_PM");
    }
    std::string ts(ts_buf);
    std::string log_path = log_dir + "/rt_" + mid + "_" + std::string(day_buf) + half + ".log";

    // 读取前一条 mac 维持哈希链连续
    std::string prev_mac = "0000000000000000";
    {
        std::ifstream fin(log_path.c_str());
        std::string line, last;
        while (std::getline(fin, line)) {
            if (!line.empty()) last = line;
        }
        size_t pos = last.rfind("\"mac\":\"");
        if (pos != std::string::npos && pos + 7 + 16 <= last.size()) {
            prev_mac = last.substr(pos + 7, 16);
        }
    }

    // 计算机器指纹（与 KernelRuntime 一致）
    const char* host = std::getenv("COMPUTERNAME");
    if (!host) host = std::getenv("HOSTNAME");
    const char* user = std::getenv("USERNAME");
    if (!user) user = std::getenv("USER");
    std::string mfp = SignHal(hal, "MFP|" + std::string(host ? host : "host") + "@" + std::string(user ? user : "user")).substr(0, 12);

    // 计算探测源码指纹与行数
    std::string probe_fp = "missing:0";
    {
        std::ifstream pfin(probe_src_path.c_str(), std::ios::binary);
        if (pfin.is_open()) {
            std::ostringstream pbuf;
            pbuf << pfin.rdbuf();
            std::string content = pbuf.str();
            int lines = 0;
            for (size_t i = 0; i < content.size(); ++i) {
                if (content[i] == '\n') ++lines;
            }
            if (!content.empty() && content[content.size() - 1] != '\n') ++lines;
            std::ostringstream fp;
            fp << SignHal(hal, content).substr(0, 8) << ":" << lines;
            probe_fp = fp.str();
        }
    }

    std::string sid = SignHal(hal, ts + "|" + mid + "|probe").substr(0, 8);
    std::ostringstream payload;
    payload << "{\"build\":\"" << EscapeJsonStr(build_ts)
            << "\",\"hal_abi\":" << abi_ver
            << ",\"probe\":\"" << probe_fp << "\"}";

    std::string mid_esc = EscapeJsonStr(mid);
    std::string name_esc = EscapeJsonStr(name);
    std::string role_esc = EscapeJsonStr(role);
    std::string canonical = ts + "|" + sid + "|" + mid_esc + "|" + name_esc + "|" +
                            role_esc + "|" + mfp + "|PROBE_RUN|" + payload.str() + "|" + prev_mac;
    std::string mac = SignHal(hal, canonical);

    std::ofstream fout(log_path.c_str(), std::ios::app | std::ios::binary);
    if (fout.is_open()) {
        fout << "{\"ts\":\"" << ts << "\""
             << ",\"sid\":\"" << sid << "\""
             << ",\"mid\":\"" << mid_esc << "\""
             << ",\"name\":\"" << name_esc << "\""
             << ",\"role\":\"" << role_esc << "\""
             << ",\"mfp\":\"" << mfp << "\""
             << ",\"ev\":\"PROBE_RUN\""
             << ",\"data\":" << payload.str()
             << ",\"prev\":\"" << prev_mac << "\""
             << ",\"mac\":\"" << mac << "\"}\n";
        fout.flush();
    }
}

// 每行输出一组对照数据。时间单位是模拟硬件周期，不是电脑实际耗时。
typedef minios::HwHalBinding Hardware;

// 同一条访问序列同时用于两块盘，避免把负载差异当成磁盘性能差异。
void MeasureDisk(Hardware& h, int disk, bool random, bool write, int depth) {
    h.disk_reset(2);
    unsigned seed = 42;
    int from = 0;
    long long sum = 0;
    int peak = 0;
    for (int i = 1; i <= 128; ++i) {
        seed = 1664525u * seed + 1013904223u;
        int to = random ? (seed >> 16) % 200 : i;
        int cost = h.probe_disk_step(disk, from, to, write, depth);
        sum += cost;
        if (cost > peak) peak = cost;
        from = to;
    }
    HwDiskStats s = {};
    h.disk_get_stats(disk, &s);
    std::cout << "disk," << disk << "," << random << "," << write << "," << depth
              << "," << sum << "," << sum / 128.0 << "," << peak << "," << s.total_gc_stalls
              << "," << s.total_thermal_throttles << "\n";
}

void ProbeDisks(Hardware& h) {
    std::cout << "\n[双盘] 盘号,随机,写入,队列深度,总周期,平均周期,峰值,GC停顿,热节流\n";
    for (int d = 0; d < 2; ++d)
        for (int random = 0; random <= 1; ++random)
            for (int write = 0; write <= 1; ++write)
                MeasureDisk(h, d, random, write, 1);
    for (int q = 2; q <= 32; q *= 2)
        MeasureDisk(h, 1, false, true, q);

    // 逐笔观察连续写，保留 GC 和热节流计数发生变化的位置。
    h.disk_reset(2);
    std::cout << "[连续写] 请求序号,写周期,累计GC停顿,累计热节流\n";
    for (int i = 1; i <= 32; ++i) {
        int cost = h.probe_disk_step(1, i - 1, i, 1, 1);
        HwDiskStats s = {};
        h.disk_get_stats(1, &s);
        std::cout << "write," << i << "," << cost << "," << s.total_gc_stalls
                  << "," << s.total_thermal_throttles << "\n";
    }

    // 固定目标磁道，只改变起点，分开观察区带和寻道距离。
    std::cout << "[机械盘] 目标磁道,跨度,读周期\n";
    for (int to = 10; to <= 190; to += 20) {
        const int spans[] = {0, 10, 80};
        for (int i = 0; i < 3; ++i) {
            int from = to < 100 ? to + spans[i] : to - spans[i];
            h.disk_reset(2);
            std::cout << "hdd," << to << "," << spans[i] << ","
                      << h.probe_disk_step(0, from, to, 0, 1) << "\n";
        }
    }

    // 先连续提交相同的写请求，按每次服务周期推进时钟，再让磁盘空闲。
    // 最后一笔写入始终是第 33 笔，避免把垃圾回收周期误认为散热效果。
    std::cout << "[散热] 空闲周期,前32写总周期,最后写周期,热节流次数,GC停顿\n";
    for (int gap = 0; gap <= 8192; gap = gap ? gap * 2 : 1) {
        h.disk_reset(2);
        int tick = 0;
        for (int i = 0; i < 32; ++i) {
            int cost = h.probe_disk_step(1, i, i + 1, 1, 1);
            for (int k = 0; k < cost; ++k) h.on_tick(tick++, 1);
        }
        for (int k = 0; k < gap; ++k) h.on_tick(tick + k, 0);
        int last = h.probe_disk_step(1, 32, 33, 1, 1);
        HwDiskStats s = {};
        h.disk_get_stats(1, &s);
        std::cout << "heat," << gap << "," << tick << "," << last << ","
                  << s.total_thermal_throttles << "," << s.total_gc_stalls << "\n";
    }
}

// TLB 缓存页号到页框的映射。切换两个进程时使用同一页号、不同页框。
void ProbeMemory(Hardware& h) {
    // 清除上一组连续写的磁盘状态，避免它影响访存实验。
    h.disk_reset(2);
    std::cout << "[地址切换] ASID开关,总周期,命中,未命中,刷新\n";
    for (int enabled = 0; enabled <= 1; ++enabled) {
        h.mmu_reset();
        h.mmu_enable_asid(enabled);
        int total = 0;
        for (int i = 0; i < 40; ++i) {
            int pid = 2 + i % 2;
            h.mmu_on_context_switch(pid);
            total += h.probe_mem_step(pid, 0, pid, 0);
        }
        HwMmuStats s = {};
        h.mmu_get_stats(&s);
        std::cout << "asid," << enabled << "," << total << "," << s.tlb_hits << ","
                  << s.tlb_misses << "," << s.tlb_flushes << "\n";
    }
    // 两个虚拟页反复交替，只有物理页框间距改变，观察哪些间距反复触发行冲突。
    std::cout << "[行缓冲] ASID开关,页框间距,总周期,冲突,未命中\n";
    for (int enabled = 0; enabled <= 1; ++enabled) {
        for (int stride = 1; stride <= 16; ++stride) {
            h.mmu_reset();
            h.mmu_enable_asid(enabled);
            int total = 0;
            for (int i = 0; i < 40; ++i)
                total += h.probe_mem_step(2, i % 2, (i % 2) * stride, 0);
            HwMmuStats s = {};
            h.mmu_get_stats(&s);
            std::cout << "dram," << enabled << "," << stride << "," << total << "," << s.dram_row_conflicts
                      << "," << s.tlb_misses << "\n";
        }
    }
}

void ProbeInterrupts(Hardware& h) {
    std::cout << "[中断] 窗口,事件间隔,服务周期,送达,合并,切回0开销,累计重配周期\n";
    for (int window = 0; window <= 8; ++window) {
        for (int gap = 1; gap <= 16; gap *= 16) {
            h.irq_reset();
            h.irq_set_coalesce(0);
            h.irq_set_coalesce(window);
            int total = 0;
            for (int i = 1; i <= 20; ++i)
                total += h.irq_on_io_complete(i * gap);
            int change = h.irq_set_coalesce_ex(0, 20 * gap + 1);
            HwIrqStats s = {};
            h.irq_get_stats(&s);
            std::cout << "irq," << window << "," << gap << "," << total << ","
                      << s.total_irqs_delivered << "," << s.total_irqs_coalesced
                      << "," << change << "," << s.total_reconf_cycles << "\n";
        }
    }
}

// 模拟两盘并行，各自空闲时立刻提交下一笔请求。内存始终执行同一序列。
void ProbeOverlap(Hardware& h) {
    std::cout << "[混合] 磁盘掩码,访存周期,盘0完成数,盘1完成数\n";
    for (int mask = 0; mask < 4; ++mask) {
        h.mmu_reset();
        h.disk_reset(2);
        h.mmu_enable_asid(0);
        int left[2] = {}, done[2] = {}, total = 0;
        for (int t = 0; t < 256; ++t) {
            for (int d = 0; d < 2; ++d) {
                if (!(mask & (1 << d))) continue;
                if (!left[d]) left[d] = h.probe_disk_step(d, done[d], done[d]+1, 1, 1);
            }
            total += h.probe_mem_step(2, t % 8, t % 8, 0);
            h.on_tick(t, left[1] > 0);
            for (int d = 0; d < 2; ++d)
                if (left[d] > 0 && --left[d] == 0) ++done[d];
        }
        std::cout << "mix," << mask << "," << total << "," << done[0] << "," << done[1] << "\n";
    }
}

} // anonymous namespace

int main(int argc, char** argv) {
    if (!ValidateProbeIdentity()) return 1;
    if (!minios::HwHal::IsReady()) {
        return 1;
    }
    minios::HwHalBinding& hal = minios::HwHal::Get();
    int abi_ver = hal.get_abi_version();
    if (argc == 2 && std::strcmp(argv[1], "--dram-stride") == 0) {
        if (!ProbeDramStride(hal)) return 1;
        RecordProbeTelemetry(hal, abi_ver);
        return 0;
    }
    std::cout << "=== MiniOS 硬件特性微基准探测示例 ===" << std::endl;
    std::cout << "成员: " << MINIOS_STUDENT_ID << " " << MINIOS_STUDENT_NAME
              << " (角色 " << MINIOS_MEMBER_ROLE << ") | HAL ABI Version: " << abi_ver << std::endl;

    /* 示例 1：探测连续访问不同数量页时的平均访存周期（可用于推断硬件 TLB 容量） */
    std::cout << "\n[探测 1] 不同工作集页数下的访存平均周期：" << std::endl;
    for (int ws = 2; ws <= 10; ++ws) {
        hal.mmu_reset();
        hal.mmu_enable_asid(1);
        long long total = 0;
        const int rounds = 20;
        for (int r = 0; r < rounds; ++r) {
            for (int pg = 0; pg < ws; ++pg) {
                total += hal.probe_mem_step(1, pg, pg, 0);
            }
        }
        HwMmuStats st;
        hal.mmu_get_stats(&st);
        std::cout << "  工作集=" << ws << " 页 | 总完成时间=" << total
                  << " | TLB命中=" << st.tlb_hits << " | TLB未命中=" << st.tlb_misses << std::endl;
    }

    hal.mmu_reset();
    /* 示例 2：对比 Disk 0 与 Disk 1 在不同磁道与读写模式下的服务周期 */
    std::cout << "\n[探测 2] Disk 0 与 Disk 1 单次读操作服务周期示例：" << std::endl;
    hal.disk_reset(2);
    std::cout << "  Disk 0 (0 -> 20 读):  " << hal.probe_disk_step(0, 0, 20, 0, 1) << " cycles" << std::endl;
    std::cout << "  Disk 0 (0 -> 160 读): " << hal.probe_disk_step(0, 0, 160, 0, 1) << " cycles" << std::endl;
    std::cout << "  Disk 1 (0 -> 160 读): " << hal.probe_disk_step(1, 0, 160, 0, 1) << " cycles" << std::endl;

    /* 示例 3：探测中断风暴在不同合并窗口下的 CPU 中断开销 */
    std::cout << "\n[探测 3] 连续 20 次 I/O 完成中断开销对比：" << std::endl;
    std::cout << "  合并窗口=0: " << hal.probe_irq_burst(20, 0) << " cycles" << std::endl;
    std::cout << "  合并窗口=2: " << hal.probe_irq_burst(20, 2) << " cycles" << std::endl;
    ProbeDisks(hal);
    ProbeMemory(hal);
    ProbeInterrupts(hal);
    ProbeOverlap(hal);

    RecordProbeTelemetry(hal, abi_ver);
    return 0;
}
