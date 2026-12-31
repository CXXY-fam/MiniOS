"""Compare page replacement policies on the same public traces (Python 3.7+)."""
import csv
from pathlib import Path
import subprocess

from accept import ROOT, collect_w4_diagnostics, parse_metrics


EXE = str(Path(ROOT) / "page_experiment.exe")
OUT = Path(ROOT) / "log" / "page-comparison"
FIELDS = "completed mem_acc pf swap_in swap_out mem_cyc irq_cyc idle_cyc total_cycles avg_tat max_wtat au_mmu_calls leak_f leak_l leak_d".split()


def run(name, args, policy, trial):
    result = subprocess.run([EXE, *args, "--page-policy", policy], cwd=ROOT,
                            capture_output=True, timeout=30)
    raw = result.stdout + result.stderr
    (OUT / f"{name}-{policy}-{trial}.txt").write_bytes(raw)
    result.check_returncode()
    text = raw.decode("gbk", errors="replace")
    config = next(line for line in text.splitlines() if line.startswith("[POLICY] "))
    m = parse_metrics(text)
    required = ("PageFaults=", "SwapIn=", "SwapOut=", "MemStallCycles=",
                "MmuStall=", "Frames=", "Locks=", "DiskBlocks=")
    if (not config.startswith(f"[POLICY] {policy} ") or "[WARN]" in text
            or any(key not in text for key in required)
            or not m["has_hal_audit"] or not m["has_hal_acct"]
            or not m["completed"] or m["completed"] != m["acct_spawned"]
            or m["completed"] != m["acct_exited"] or m["pf"] != m["swap_in"]
            or m["mem_acc"] - m["pf"] != m["au_mmu_calls"]
            or m["mem_cyc"] != m["au_mmu_stall"]
            or any(m[k] for k in ("leak_f", "leak_l", "leak_d"))
            or m["total_cycles"] != sum(m[k] for k in ("exec_cyc", "mem_cyc", "irq_cyc", "idle_cyc"))
            or (name == "W4" and collect_w4_diagnostics(m))):
        raise RuntimeError(f"Check {name}-{policy}-{trial}.txt")
    return config.split(" ", 2)[2], [m[k] for k in FIELDS]


def main():
    if not Path(EXE).is_file():
        raise SystemExit("Build the page_experiment target in CLion first.")
    OUT.mkdir(parents=True, exist_ok=True)
    cases = {"W2": ["--workload", "workloads/w2_vm_swap.wk"], "W4": ["--case", "0"]}
    # Three frames: preload one dirty and two clean pages, then force eviction.
    for name, last in (("reuse-dirty", 0), ("reuse-clean", 4096)):
        trace = OUT / (name + ".wk")
        trace.write_text("CONFIG 12288 4096 1 1 0 0\nPROC reuse 0 0\n"
                         "STORE 0\nLOAD 4096\nLOAD 8192\nLOAD 12288\n"
                         f"LOAD {last}\nEXIT\nENDPROC\n", encoding="ascii")
        cases[name] = ["--workload", trace.relative_to(ROOT).as_posix()]

    rows = []
    for name, args in cases.items():
        configs = set()
        for policy in ("lru", "clock"):
            trials = [run(name, args, policy, i) for i in range(1, 4)]
            if any(trial != trials[0] for trial in trials[1:]):
                raise RuntimeError(f"Non-repeatable: {name} {policy}")
            config, metrics = trials[0]
            configs.add(config)
            rows.append([name, policy, config, *metrics])
        if len(configs) != 1:
            raise RuntimeError(f"Configuration changed: {name}")
    with (OUT / "results.csv").open("w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        writer.writerow(["case", "policy", "config", *FIELDS])
        writer.writerows(rows)
    print(OUT / "results.csv")


if __name__ == "__main__":
    main()
