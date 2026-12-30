"""Validate --dram-stride output and retain one lossless trace per distinct input pattern."""
import csv
import itertools
import sys


def summarize(source, target):
    rows = csv.reader(source)
    if next(rows, []) != "pages,base_frame,stride_frames,repeat,step,page,frame,cycles,tlb_miss,row_hit,row_conflict".split(","):
        raise ValueError("Expected hw_probe_demo --dram-stride CSV")
    traces = {}
    for pages, base, stride, run in itertools.product((2, 4), (0, 5, 17), range(1, 25), range(1, 4)):
        trace = []
        for i in range(40):
            page = i % pages
            expected = [pages, base, stride, run, i, page, base + page * stride]
            row = list(map(int, next(rows, [])))
            if len(row) != 11 or row[:7] != expected:
                raise ValueError("Unexpected or missing address at {}".format(expected))
            cycles, miss, hit, conflict = row[7:]
            if cycles < 1 or miss not in (0, 1) or (hit, conflict) not in ((0, 0), (1, 0), (0, 1)):
                raise ValueError("Invalid counters at {}".format(expected))
            trace.append((cycles, miss, hit, conflict))
        if traces.setdefault((pages, stride), trace) != trace:
            raise ValueError("Traces differ across bases or repeats at {}".format(expected[:4]))
    if next(rows, None) is not None:
        raise ValueError("Unexpected trailing data")

    out = csv.writer(target, lineterminator="\n")
    out.writerow(["pages", "stride_frames", "frame_offsets", "total_cycles", "mean_cycles",
                  "warm_mean", "tlb_misses", "warm_misses", "row_hits", "row_conflicts",
                  "cycles", "tlb_miss", "row_hit", "row_conflict"])
    for (pages, stride), trace in sorted(traces.items()):
        cycles, misses, hits, conflicts = zip(*trace)
        out.writerow([pages, stride, " ".join(str(i * stride) for i in range(pages)),
                      sum(cycles), sum(cycles) / len(trace), sum(cycles[pages:]) / (len(trace) - pages),
                      sum(misses), sum(misses[pages:]), sum(hits), sum(conflicts)] +
                     [" ".join(map(str, seq)) for seq in (cycles, misses, hits, conflicts)])


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("Usage: python probe/summarize_dram.py INPUT.csv OUTPUT.csv")
    with open(sys.argv[1], encoding="utf-8-sig", newline="") as src, \
            open(sys.argv[2], "w", encoding="utf-8", newline="") as dst:
        summarize(src, dst)
