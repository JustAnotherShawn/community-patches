"""Verify the two archived reports and print a shape-by-shape comparison. No network."""

import csv
import json
import struct
import sys
from collections import Counter
from hashlib import sha256
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import metal_probe as probe

if not __debug__ or len(sys.argv) != 2:
    raise SystemExit(
        "Usage: python3 verify.py /path/to/metal-210684-20261227-195630.txt (without -O)"
    )


def read(path, digest):
    raw = Path(path).read_bytes()
    if sha256(raw).hexdigest() != digest:
        raise SystemExit(
            f"Unexpected file digest for {Path(path).name}. Use the archived raw files."
        )
    return json.loads(raw)


def report(path, digest):
    data = read(path, digest)
    assert (
        data["probe"]
        == sha256((HERE.parent / "metal_probe.py").read_bytes()).hexdigest()
    )
    rows = data["records"]
    assert probe.tally(rows) == data["summary"] and data["summary"]["complete"]
    return (
        {tuple(r["program"]): r["source"] for r in rows if "program" in r},
        {tuple(r["test"]): r for r in rows if "test" in r},
    )


def half_after_bf16():
    # Enumerate all finite BF16 values representable after rounding to FP16.
    words = set()
    for w in range(65536):
        if w & 0x7F80 == 0x7F80:
            continue
        x = struct.unpack(">f", struct.pack(">I", w << 16))[0]
        try:
            words.add(int.from_bytes(struct.pack(">e", x), "big"))
        except OverflowError:
            pass
    return words


src4, m4 = report(
    sys.argv[1], "54ffdb69a17a781d086e723921a83d0e99f888de26955b16338a2345b79f0b44"
)
src5, m5 = report(
    HERE.parent / "m5-metal.txt",
    "daed23a1ba4c292ba3b2b8a219e4a3f977764c7c53d58a6193efd7aadc6f88f3",
)
assert src4 == src5 and len(src4) == 142 and m4.keys() == m5.keys() and len(m4) == 688
saved = read(
    HERE / "predictions.json",
    "f6db55236ae01aa648216b436035927e6d8dfa27f9e63d2d4abf809c97d67a19",
)
pred = {(r["qk"], r["v"], r["causal"]): r for r in saved["rows"]}
assert set(pred) == set(probe.SHAPES)
writer = csv.writer(sys.stdout, lineterminator="\n")
writer.writerow(
    ["set", "D_QK", "D_V", "causal", "forecast", "M4 Inductor", "M4 MPS", "M5 Inductor"]
)


def render(cols):
    return " ".join(map(str, sorted(map(int, cols)))) or "clean"


for (q, v, m), r in sorted(pred.items()):
    assert r["prior"] == ((q, v, m) in probe.PRIMARY)
    if r["prior"]:
        assert src4[q, v, m, "metal", "original"] == r["source"]

    def observed(records, path, q=q, v=v, m=m):
        ones, tags = (
            records[q, v, m, path, "original", k, v, v]["columns"]
            for k in ("ones", "tags")
        )
        assert ones == tags
        return render(ones)

    writer.writerow(
        [
            "calibration" if r["prior"] else "new",
            q,
            v,
            int(m),
            render(r["prediction"]),
            observed(m4, "inductor"),
            observed(m4, "mps"),
            observed(m5, "inductor"),
        ]
    )
# Check the original forecasts, then separately check the other controls and variants.
possible = half_after_bf16()
wrong, totals, failures = Counter(), Counter(), Counter()
for key, r in m4.items():
    q, v, causal, path, variant, kind, vs, os = key
    assert not any(
        r[k] or m5[key][k] for k in ("unwritten", "repeat_changes", "padding_changes")
    )
    assert not m5[key]["columns"]
    n = 32 if causal and kind in ("cancel", "mix") else 128
    cols = (
        pred[q, v, causal]["prediction"]
        if variant in ("original", "no_headers")
        else []
    )
    assert r["columns"] == {str(c): {"fp16": n} for c in cols}, key
    assert r["counts"].get("fp16", 0) == len(cols) * n
    assert (
        r["counts"].get("fp32" if variant == "fp32" else "bf16", 0)
        == (v - len(cols)) * n
    )
    if kind == "mix":
        for c in cols:
            for h in range(2):
                _, direct, late = probe.expectations(kind, h, c)
                assert direct != late and direct not in possible
    if path == "metal":
        paired = m4[q, v, causal, "mps", variant, kind, vs, os]
        assert all(paired[x] == r[x] for x in ("columns", "counts", "first", "watch"))
    totals[path, variant] += v * n
    wrong[kind] += n * len(cols)
    failures[kind] += bool(cols)
new = [r["prediction"] for r in pred.values() if not r["prior"]]
assert (len(new), sum(map(bool, new)), sum(map(len, new))) == (29, 6, 42)
assert (sum(failures.values()), sum(wrong.values()), wrong["mix"]) == (
    224,
    130240,
    23392,
)
print(
    f"Verified {len(new)} new shapes, {sum(map(len, new))} affected shape-column pairs. {sum(wrong.values())} wrong words in {sum(failures.values())} tests, including {wrong['mix']} distinguishing mix words. Reciprocal clean on {totals['mps', 'reciprocal']} MPS and {totals['metal', 'reciprocal']} native Metal words.",
    file=sys.stderr,
)
