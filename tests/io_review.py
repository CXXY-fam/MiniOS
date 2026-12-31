"""Run with Python 3.8+ from the project root after building MiniOS."""
import csv
from pathlib import Path
import random
import subprocess
import sys
from statistics import mean

from mixed_perf import workload

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from accept import parse_metrics

# 字母表示指令，重复的字母提高该指令在随机负载中的出现频率。
MIXES = dict(read="LLLCR", mix="LLSWCRD", write="DDDSCL", disk="RRRRDCL", ssd="DDDDCRC")
OPS = dict(L="LOAD", S="STORE", C="COMPUTE", R="DISK_R 0", D="DISK_W 1", W="DISK_W 0")
FIELDS = "total_cycles avg_tat max_wtat irq_cyc idle_cyc ssd_gc thermal_throt".split()


def generate(seed, mode):
    if mode == "short":
        return workload(seed)
    rng = random.Random(seed)
    lines = [f"CONFIG 32768 4096 2 1 1 {seed % 2}"]
    for i in range(10):
        lines.append(f"PROC p{i} {rng.randrange(8)} {i % 3}")
        for _ in range(2 if i % 3 == 0 else 7):
            op = rng.choice(MIXES[mode])
            if op in "LS":
                arg = rng.randrange(5) * 4096
            elif op == "C":
                arg = rng.randint(1, 4)
            else:
                arg = rng.randrange(198)
            lines.append(f"{OPS[op]} {arg}")
        lines.extend(["EXIT", "ENDPROC"])
    return "\n".join(lines) + "\n"


def run(folder, name, trace):
    path = folder / (name + ".wk")
    path.write_text(trace, encoding="ascii")
    result = subprocess.run([str(ROOT / "MiniOS.exe"), "--workload", str(path)],
                            cwd=ROOT, capture_output=True, timeout=15)
    data = result.stdout + result.stderr
    path.with_suffix(".txt").write_bytes(data)
    result.check_returncode()
    m = parse_metrics(data.decode("gbk", errors="replace"))
    expected = sum(line.startswith("PROC ") for line in trace.splitlines())
    if not (m["completed"] == m["acct_spawned"] == m["acct_exited"] == expected
            and m["total_cycles"] == m["au_hal_ticks"]
            and m["irq_cyc"] == m["au_irq_total"]
            and not any(m[k] for k in ("leak_f", "leak_l", "leak_d", "skipped"))):
        raise RuntimeError(f"Check {path.with_suffix('.txt')}")
    return [m[k] for k in FIELDS]


def main():
    start = int(sys.argv[1]) if len(sys.argv) > 1 else 500
    folder = ROOT / "log" / f"io-review-{start}"
    folder.mkdir(parents=True, exist_ok=False)
    rows = []
    with (folder / "summary.csv").open("w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["case"] + FIELDS)
        for mode in [*MIXES, "short"]:
            for seed in range(start, start + 20):
                name = f"{mode}{seed}"
                row = run(folder, name, generate(seed, mode))
                rows.append(row)
                writer.writerow([name] + row)
    print(len(rows), dict(zip(FIELDS, (round(mean(c), 3) for c in zip(*rows)))))


if __name__ == "__main__":
    main()
