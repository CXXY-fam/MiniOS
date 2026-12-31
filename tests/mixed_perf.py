"""Run from the repository root: python tests/mixed_perf.py MiniOS.exe"""
import random
import re
import subprocess
import sys
from pathlib import Path
from statistics import mean


def workload(seed):
    rng = random.Random(seed)
    lines = [f'CONFIG 65536 4096 2 1 {seed % 2} {seed // 2 % 2}']
    for i in range(18):
        t = rng.randrange(10 if seed % 3 else 100)
        lines.append(f'PROC job{i} {t} {rng.randrange(3)}')
        kind = i % 6
        if kind == 0:
            lines.append(f'COMPUTE {rng.randrange(15, 40)}')
        elif kind == 1:
            lines.append(f'COMPUTE {rng.randrange(1, 5)}')
        elif kind == 2:
            lines.append(f'DISK_R {seed % 2} {rng.randrange(200)}')
        else:
            for _ in range(rng.randrange(3, 7)):
                if kind == 3:
                    lines.append(f'{rng.choice(["LOAD", "LOAD", "STORE"])} {4096 * rng.randrange(3)}')
                else:
                    lines.append(f'{rng.choice(["DISK_R", "DISK_W"])} {kind % 2} {rng.randrange(200)}')
                lines.append(f'COMPUTE {rng.randrange(1, 4)}')
        lines.extend(['EXIT', 'ENDPROC'])
    return '\n'.join(lines) + '\n'


def run(exe, path):
    raw = subprocess.check_output([str(Path(exe).resolve()), '--workload', str(path)], timeout=15)
    data = dict(re.findall(r'(\w+)=([0-9.]+)', raw.decode('gbk', errors='replace')))
    for k in ('CompletedProcs', 'Spawned', 'Exited', 'Frames', 'Locks', 'DiskBlocks'):
        if int(data[k]) != (18 if k in ('CompletedProcs', 'Spawned', 'Exited') else 0):
            raise RuntimeError((path, k, data[k]))
    if data['TotalTicks'] != data['HalTicks'] or data['IrqTotal'] != data['IrqCycles']:
        raise RuntimeError(path)
    return [float(data[k]) for k in 'TotalTicks AvgTurnaround MaxWeightedTurnaround IdleIoCycles IrqCycles SSDGcStalls ThermalThrottles'.split()]


if __name__ == '__main__':
    folder = Path('build/mixed_perf')
    folder.mkdir(parents=True, exist_ok=True)
    print('exe  T R W Idle IRQ GC Thermal (means)')
    for exe in sys.argv[1:]:
        rows = []
        for seed in range(24):
            path = folder / f'mix{seed}.wk'
            path.write_text(workload(seed), encoding='ascii')
            rows.append(run(exe, path))
        print(exe, *(round(mean(col), 3) for col in zip(*rows)), flush=True)
