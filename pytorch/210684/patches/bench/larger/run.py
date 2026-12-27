import ctypes as ct
import hashlib
import json
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from numpy.ctypeslib import ndpointer

root = Path(__file__).resolve().parent
cross = root.parent
shapes = [
    (80, 80, True),
    (96, 96, False),
    (96, 80, True),
    (96, 88, True),
    (96, 96, True),
]
sizes = [(2, 64), (2, 127), (2, 129), (2, 256), (2, 512), (2, 1024), (8, 512)]
names = ["stock", "reciprocal", "limit8", "unit", "guarded"]


def check(code):
    if code:
        raise RuntimeError("Metal error " + str(code))


def builder(tmp):
    fn = Path(tmp) / "host.dylib"
    subprocess.run(
        [
            "/usr/bin/xcrun",
            "--sdk",
            "macosx",
            "clang++",
            "-std=c++17",
            "-O2",
            "-fobjc-arc",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-dynamiclib",
            "-framework",
            "Metal",
            "-framework",
            "Foundation",
            str(root / "host.mm"),
            "-o",
            str(fn),
        ],
        check=True,
    )
    lib = ct.CDLL(str(fn))
    I = ct.c_int
    Arr = lambda t: ndpointer(dtype=t, flags="C_CONTIGUOUS")
    lib.prepare.argtypes = [I, ct.c_char_p]
    lib.setup.argtypes = [I] * 5 + [Arr(np.int64), Arr(np.int32)] + [Arr(np.uint16)] * 3
    lib.bench.argtypes = [I, I, Arr(np.uint16), ct.POINTER(ct.c_double)]
    return lib


def layout(h, l, q, d, m):
    stride = lambda v: [h * l * v, l * v, v, 1]
    b = 128 if m else 1 << 30
    n = (l + b - 1) // b
    sparse = [n, n, 1, n * n, n * n, n, 1]
    params = (
        [1, 1, h, h, l, l]
        + 2 * stride(q)
        + 2 * stride(d)
        + [b, 1, 1, 1]
        + sparse
        + [b]
        + sparse * m
    )
    assert len(params) == 34 + 7 * m and params[33] == b and params[29] == n * n
    # One partially masked diagonal block per query block. All earlier blocks
    # are complete. One implicit dense block when masking is off.
    pc = np.ones(n, dtype=np.int32)
    part = np.zeros((n, n), dtype=np.int32)
    part[:, 0] = np.arange(n)
    fc = np.arange(n, dtype=np.int32)
    full = np.tile(fc, (n, 1))
    arrays = [pc, part] + ([fc, full] if m else [])
    slab = np.concatenate([v.ravel() for v in arrays])
    assert slab.size == (n + n * n) * (1 + m)
    for i in range(l):
        bi = i // b
        blocks = [int(part[bi, 0])] + (list(full[bi, : fc[bi]]) if m else [])
        assert sorted(blocks) == list(range(bi + 1)) and blocks[0] == bi
        assert i // 32 * 32 // b == bi
    return np.array(params, np.int64), slab


def words(x):
    a = np.asarray(x, dtype=np.float32).view(np.uint32)
    return ((a + 0x7FFF + ((a >> 16) & 1)) >> 16).astype(np.uint16)


def real(w):
    return (w.astype(np.uint32) << 16).view(np.float32).astype(np.float64)


def gold(q, k, v, mask):
    _h, l, d = q.shape
    points = sorted(
        {r for r in [0, 1, 13, 31, 32, 63, 126, 127, 128, 129, l // 2, l - 1] if r < l}
    )
    a, b, c = real(q[:, points, :]), real(k), real(v)
    scores = (a @ b.transpose(0, 2, 1)) / np.sqrt(float(d))
    if mask:
        scores = np.where(
            np.arange(l)[None, None, :] > np.array(points)[None, :, None],
            -np.inf,
            scores,
        )
    w = np.exp(scores - scores.max(axis=2, keepdims=True))
    w /= w.sum(axis=2, keepdims=True)
    exact = w @ c
    if mask:
        assert np.array_equal(exact[:, 0, :], c[:, 0, :])
    return points, exact


def variants(key):
    paths = [
        cross / "src" / (key + "_" + v + ".metal")
        for v in ["original", "reciprocal", "original_limit8"]
    ]
    a, b, c = [p.read_bytes() for p in paths]
    manifest = json.loads((cross / "inputs.json").read_text())
    for name, raw in zip(["original", "reciprocal"], [a, b]):
        assert hashlib.sha256(raw).hexdigest() == manifest[key + "_" + name]["source"]
    assert c.replace(b"\n#pragma clang loop unroll_count(8)\n        ", b"") == a
    assert c.count(b"unroll_count(8)") == 1 and b"o_acc[d] * inv_row_sum" in b
    u, g = [
        (cross / "src" / (key + "_" + name + ".metal")).read_bytes()
        for name in ["unit", "branch"]
    ]
    assert a.replace(b"(long)d * stride_ok", b"(long)d") == u
    assert b"if (stride_ok == 1)" in g and g.count(b"bfloat(o_acc[d] / row_sum)") == 2
    return [a, b, c, u, g]


def main(tmp, offline=False):
    lib = builder(tmp)
    rng = np.random.default_rng(210684)
    count = 0
    records = []
    for q, d, m in shapes:
        key = f"q{q}v{d}" + ("c" if m else "p")
        for i, src in enumerate(variants(key)):
            if not offline:
                check(lib.prepare(i, src))
        for h, l in sizes:
            p, slab = layout(h, l, q, d, m)
            Q, K, V = [
                words(rng.standard_normal((h, l, v), dtype=np.float32))
                for v in [q, q, d]
            ]
            pts, ref = gold(Q, K, V, m)
            # Constant by key with unique column words, exactly representable.
            tags = np.empty_like(V)
            tags[:] = 0x3F80 + np.arange(d)
            zero = np.zeros_like(Q)
            if offline:
                test_ref = gold(zero, zero, tags, m)[1]
                assert np.array_equal(words(test_ref), tags[:, pts, :])
                count += 1
                continue

            def run(i, reps, V=V):
                out = np.empty_like(V)
                timing = ct.c_double()
                check(lib.bench(i, reps, out, ct.byref(timing)))
                assert not np.any((out & 0x7F80) == 0x7F80)
                return out, timing.value

            check(lib.setup(h, l, q, d, m, p, slab, zero, zero, tags))
            guards = [int(np.count_nonzero(run(i, 1)[0] != tags)) for i in range(5)]
            # Unit-only kernel excluded here. Test an actual two-word stride plus sentinels.
            p2 = p.copy()
            p2[18:22] *= 2
            check(lib.setup(h, l, q, d, m, p2, slab, zero, zero, tags))
            padding = {}
            for i in (0, 2, 4):
                dst = np.empty((h, l, d * 2), np.uint16)
                timer = ct.c_double()
                check(lib.bench(i, 1, dst, ct.byref(timer)))
                padding[names[i]] = [
                    int(np.count_nonzero(dst[:, :, ::2] != tags)),
                    int(np.count_nonzero(dst[:, :, 1::2] != 65535)),
                ]
            check(lib.setup(h, l, q, d, m, p, slab, Q, K, V))
            first = [run(i, 1)[0] for i in range(5)]
            times = [[] for _ in names]
            changes = [0] * 5
            reps = {64: 16, 127: 8, 129: 8, 256: 4, 512: 2, 1024: 1}[l] if h == 2 else 1
            # Balanced order. Each variant occupies each position twice.
            for rotation in range(10):
                order = [(i + rotation) % 5 for i in (0, 1, 4, 2, 3)]
                if rotation >= 5:
                    order.reverse()
                for i in order:
                    again, t = run(i, reps)
                    changes[i] += int(np.count_nonzero(first[i] != again))
                    times[i].append(t)
            row = {
                "stride2": padding,
                "shape": key,
                "heads": h,
                "n": l,
                "reps": reps,
                "outputs": V.size,
                "sampled": ref.size,
                "results": {},
            }
            for i, name in enumerate(names):
                error = np.abs(real(first[i][:, pts, :]) - ref)
                row["results"][name] = {
                    "wrong_tags": guards[i],
                    "repeat_changes": changes[i],
                    "different": int(np.count_nonzero(first[i] != first[0])),
                    "max_abs": float(np.max(error)),
                    "mae": float(np.mean(error)),
                    "first_row": int(np.count_nonzero(first[i][:, 0] != V[:, 0]))
                    if m
                    else None,
                    "us": times[i],
                    "median": statistics.median(times[i]),
                }
            records.append(row)
            print(json.dumps(row, separators=(",", ":")), flush=True)
    if offline:
        assert count == 35
        print("35 layouts, references, source validation and host build passed")
    else:
        assert len(records) == 35
        print("Complete")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    with tempfile.TemporaryDirectory() as tmp:
        main(tmp, "--offline" in sys.argv)
