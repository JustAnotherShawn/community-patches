"""Run the four issue controls with qc and qcx from review/probes/runner."""
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent


def run(exe, file, streaming=False):
    args = [exe, file, "2", "1"] if streaming else [exe, "sql", file, "8192", "1"]
    output = subprocess.check_output(args, text=True)
    if "# ERROR" in output:
        raise RuntimeError(output[:500])
    groups = []
    for block in output.split("==\n"):
        if "# " not in block:
            continue
        rows = [s.split("\t") for s in block.splitlines() if s and not s.startswith("# ")]
        if streaming:
            assert all(row[-1].startswith("@") for row in rows)
            rows = [row[:-1] for row in rows]
        groups.append(sorted(rows, key=lambda row: int(row[0])))
    return groups


def measure(qc, qcx):
    variance, = run(qc, HERE / "28099.sql")
    specials, = run(qc, HERE / "26222.sql")
    dictionary, = run(qc, HERE / "28063.sql")
    peers = run(qcx, HERE / "26689.sql", True)
    partitions = run(qcx, HERE.parent / "review/probes/split-partition.sql", True)
    assert [len(variance), len(specials), len(dictionary)] == [4, 7, 5]
    assert [len(q) for q in peers] == [4, 4]
    assert [len(q) for q in partitions] == [4, 4]
    return {
        "28099_variance_then_stddev": [r[1] for r in variance],
        "26222_rows_failing_sum_or_avg": [int(i) for i, s, a in specials if (s, a) != ("true", "true")],
        "28063_sum_and_zero_offset_count": [[int(s), int(n)] for _, s, n in dictionary],
        "26689_rank_dense_rank_group_size": [
            [[int(x) for x in row[2:5]] for row in q] for q in peers
        ],
        "26689_partition_counts": [[int(r[2]) for r in q] for q in partitions],
    }


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 5:
        raise SystemExit("python3.12 -B check.py STOCK_QC STOCK_QCX CANDIDATE_QC CANDIDATE_QCX")
    stock = measure(*sys.argv[1:3])
    candidate = measure(*sys.argv[3:5])
    print(json.dumps({"stock": stock, "candidate": candidate}, indent=2))
    # Ordered classes by id are [B, B, A, A], each with two peers.
    expected_peers = [[3, 2, 2], [3, 2, 2], [1, 1, 2], [1, 1, 2]]
    assert list(map(float, candidate["28099_variance_then_stddev"])) == [8.64, 8.64, 2, 0]
    assert candidate["26222_rows_failing_sum_or_avg"] == []
    assert candidate["28063_sum_and_zero_offset_count"] == [[3, 2], [3, 2], [7, 1], [12, 1], [16, 1]]
    assert candidate["26689_rank_dense_rank_group_size"] == [expected_peers] * 2
    assert candidate["26689_partition_counts"] == [[1, 2, 1, 2]] * 2
