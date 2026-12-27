"""PyTorch #210684. Test the proposed D_V - 32 offset, including clean widths.

Run python3 width_words.py in the original MPS environment. Add --full to
sweep D_V at fixed D_QK=128 and compare masked, plain and scalar paths.
--self-test needs only Python. This script never patches installed files.
"""
import argparse
import hashlib
import json
import os
import platform
import re
import struct
import sys

ROWS = 128  # two heads of 64 rows


def cases(full):
    # Reproduce both original shapes. Hold the shared KV tile at 96 in
    # the small sweep. A hole at 88 would be interesting in its own right.
    shapes = [(80, 80, True), (96, 96, False), (96, 80, True),
              (96, 88, True), (96, 96, True)]
    if full:
        for masked in (True, False):
            shapes.extend((128, v, masked) for v in range(64, 129, 8))
            shapes.extend((q, v, masked) for q, v in [
                (64, 80), (80, 80), (80, 96), (96, 80), (96, 88), (96, 96),
                (95, 80), (95, 96)])
    return list(dict.fromkeys(shapes))


def emit(data):
    print(json.dumps(data, separators=(",", ":"), allow_nan=False), flush=True)


def predicted(d):
    return list(range(d - 32, d - 29))


def values(d, kind):
    if kind == "ones":
        return [1.] * d
    if kind == "constant80":
        return [(i - 40) / 32 for i in range(d)]
    # Every column has its own exact, nonzero value. The first d words
    # are invariant when the width increases. BF16 and FP16 codes differ.
    return [1. + i / 128 for i in range(d)]


def codes(sequence):
    want, half = [], []
    for x in sequence:
        word, low = struct.unpack(">HH", struct.pack(">f", x))
        assert low == 0 and struct.unpack(">e", struct.pack(">e", x))[0] == x
        want.append(word)
        half.append(struct.unpack(">H", struct.pack(">e", x))[0])
    return want, half


def inspect(raw, sequence):
    d = len(sequence)
    want, half = codes(sequence)
    if len(raw) != ROWS * d:
        raise ValueError("wrong output size")
    columns, first, sample = {}, [[], []], None
    other_word_sources = {}
    for i, v in enumerate(raw):
        word = v & 65535
        row, col = divmod(i, d)
        if word == want[col]:
            continue
        counts = columns.setdefault(col, [0, 0])
        counts[0] += 1
        counts[1] += int(word == half[col])
        if word != half[col] and len(set(want)) == d:
            key = (f"bf16[{want.index(word)}]" if word in want else
                   f"fp16[{half.index(word)}]" if word in half else "unclassified")
            other_word_sources[key] = other_word_sources.get(key, 0) + 1
        if row % 64 == 0:
            first[row // 64].append(col)
        if sample is None:
            sample = [row // 64, row % 64, col, hex(word), hex(want[col]), hex(half[col])]
    bad = sum(c[0] for c in columns.values())
    hits = sum(c[1] for c in columns.values())
    pattern = {c: [ROWS, ROWS] for c in predicted(d)}
    label = "clean" if not bad else "exact_band" if columns == pattern else "other"
    return dict(elements=len(raw), bad=bad, half_hits=hits, columns=columns,
                row0=first, first_hit=sample, other_sources=other_word_sources, status=label)


def kernel_info(source):
    constants = {name: int(n) for name, n in re.findall(
        r"constant int (D_QK|D_V|BLOCK_M|BLOCK_N|KV_DIM)\s*=\s*(\d+)", source)}
    return dict(constants=constants,
                family="mma" if "simdgroup_multiply_accumulate" in source else "other",
                write="divide" if "o_acc[d] / row_sum" in source else
                      "reciprocal" if "inv_row_sum" in source else "unknown",
                sha256=hashlib.sha256(source.encode()).hexdigest())


def self_test():
    for q, d, masked in cases(True):
        for kind in ["ones", "tags"] + (["constant80"] if (q, d, masked) == (80, 80, True) else []):
            vv = values(d, kind)
            w, h = codes(vv)
            if kind == "tags":
                assert w == [0x3f80+i for i in range(d)]
                assert h == [0x3c00+8*i for i in range(d)]
            assert inspect(w * ROWS, vv)["status"] == "clean"
            z = w[:]
            for i in predicted(d):
                z[i] = h[i]
            r = inspect(z * ROWS, vv)
            assert r["status"] == "exact_band" and r["bad"] == r["half_hits"] == 384
            assert r["row0"] == [predicted(d)] * 2
            noisy = z * ROWS
            noisy[0] = 0
            assert inspect(noisy, vv)["status"] == "other"
            assert inspect(z + w * (ROWS-1), vv)["status"] == "other"
            if kind == "tags":
                swapped = w * ROWS
                swapped[0], swapped[1] = h[1], w[0]
                assert inspect(swapped, vv)["other_sources"] == {"fp16[1]": 1, "bf16[0]": 1}
    emit(dict(self_test="pass", full_shapes=len(cases(True))))


def causal(b, h, q, k):
    return q >= k


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--full", action="store_true")
    parser.add_argument("--self-test", action="store_true")
    opts = parser.parse_args()
    if opts.self_test:
        return self_test()
    os.environ["TORCHINDUCTOR_FORCE_DISABLE_CACHES"] = "1"
    import torch
    from torch.nn.attention.flex_attention import create_block_mask, flex_attention
    from torch._inductor.runtime import runtime_utils as ru
    if not torch.backends.mps.is_available():
        raise SystemExit("Requires PyTorch with MPS on an Apple Silicon Mac.")
    shapes = cases(opts.full)
    emit(dict(torch=torch.__version__, revision=torch.version.git_version,
              macOS=platform.mac_ver()[0], python=platform.python_version(),
              shapes=len(shapes), disable_caches=1,
              fast_math=os.getenv("PYTORCH_MPS_FAST_MATH", "unset"),
              fallback=os.getenv("PYTORCH_ENABLE_MPS_FALLBACK", "unset")))
    mask = create_block_mask(causal, B=None, H=None, Q_LEN=64, KV_LEN=64, device="mps")
    # Observe generated source without changing the arguments, shader or output.
    # A missing observation is explicitly reported. Never infer the kernel path.
    original = ru.compile_mps_shader
    seen = []

    def observe(src, *args, **kwargs):
        library = original(src, *args, **kwargs)
        if "kernel void flex_attn_fwd" in src:
            seen.append(kernel_info(src))
        return library

    def words(t, width):
        if t.shape != (1, 2, 64, width) or t.dtype != torch.bfloat16:
            raise RuntimeError("unexpected tensor shape or dtype")
        return t.detach().cpu().contiguous().view(torch.int16).flatten().tolist()

    ru.compile_mps_shader = observe
    errors = 0
    try:
        for qk, d, masked in shapes:
            rec = dict(qk=qk, dv=d, causal=masked, predicted=predicted(d))
            try:
                torch.compiler.reset()
                seen.clear()
                f = torch.compile(flex_attention, fullgraph=True, dynamic=False)
                kwargs = {"block_mask": mask} if masked else {}
                z = torch.zeros((1, 2, 64, qk), device="mps", dtype=torch.bfloat16)
                kinds = ["ones", "tags"]
                if (qk, d, masked) == (80, 80, True):
                    kinds.append("constant80")
                for kind in kinds:
                    seq = values(d, kind)
                    v = torch.tensor(seq, dtype=torch.bfloat16).expand(1, 2, 64, d).contiguous().to("mps")
                    if [i & 65535 for i in words(v, d)] != codes(seq)[0] * ROWS:
                        raise RuntimeError("V bytes changed on input")
                    a = words(f(z, z, v, **kwargs), d)
                    b = words(f(z, z, v, **kwargs), d)
                    rec[kind] = inspect(a, seq)
                    rec[kind]["repeat_changes"] = sum(x != y for x, y in zip(a, b))
                    if a != b:
                        rec[kind]["repeat"] = inspect(b, seq)
                rec["kernels"] = list(seen)
            except Exception as exc:
                errors += 1
                rec["error"] = type(exc).__name__
                print("Failed", qk, d, masked, str(exc)[:400], file=sys.stderr)
            emit(rec)
    finally:
        ru.compile_mps_shader = original
    if errors:
        raise SystemExit(f"{errors} incomplete shapes. Do not count failures as clean.")


if __name__ == "__main__":
    main()
