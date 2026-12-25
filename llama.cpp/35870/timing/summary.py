"""Summarize paired throughput differences from the two replay CSVs."""
import csv
import math
from pathlib import Path
import statistics as stats
import sys


def report(folder, threads):
    rows = {}
    with (folder / f"fa-{threads}.csv").open(newline="") as data:
        for row in csv.DictReader(data):
            key = int(row["active"]), int(row["trial"]), int(row["pad"])
            us = float(row["us"])
            if (key in rows or row["mode"] != "study" or int(row["t"]) != threads
                    or not math.isfinite(us) or us <= 0):
                raise ValueError(f"Invalid timing row: {row}")
            rows[key] = us
    if len(rows) != 4 * 18 * 3:
        raise ValueError(f"Expected 216 timing rows for {threads} workers")
    for length in (256, 512, 4096, 8192):
        for pad in (64, 128):
            gains = [100 * (rows[length, i, 1] / rows[length, i, pad] - 1)
                     for i in range(18)]
            q1, _, q3 = stats.quantiles(gains)
            print(f"{threads:7d} {length:5d} {pad:3d} {stats.median(gains):+7.2f}% "
                  f"[{q1:+5.1f}%, {q3:+5.1f}%]  {sum(g > 0 for g in gains):2d}/18")


if __name__ == "__main__":
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).parent
    print("workers  rows pad   median    middle 50%     wins")
    for count in (4, 8):
        report(root, count)
