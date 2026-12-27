"""Compare both MPS paths with CPU FP64 on the same BF16 inputs.

Reproduces the seed and case order from qwopqwop200's PyTorch #210684.
Adds a constant-one control and checks the raw 16-bit output words.
Run with python3 compare_words.py in an existing PyTorch environment on a Mac.
No downloads, model, torch modifications or network calls.
"""
import hashlib
import json
import math
import os
import platform
import struct

import torch
from torch.nn.attention.flex_attention import create_block_mask, flex_attention


def inspect_words(actual, expected, width):
    """Compare signed int16 storage words on CPU for the two exact controls."""
    if len(actual) != len(expected) or not actual or len(actual) % width:
        raise ValueError("unexpected number of words")
    mismatches = [0] * width
    fp16_hits = [0] * width
    for i, (got, want) in enumerate(zip(actual, expected)):
        if got == want:
            continue
        c = i % width
        mismatches[c] += 1
        value = struct.unpack(">f", struct.pack(">hH", want, 0))[0]
        half = struct.unpack(">h", struct.pack(">e", value))[0]
        if got == half:
            fp16_hits[c] += 1
    return {
        "elements": len(actual), "bf16_mismatches": sum(mismatches),
        "exact_fp16_matches_among_mismatches": sum(fp16_hits),
        "by_column_mismatches_and_fp16_matches": {
            str(c): [count, fp16_hits[c]] for c, count in enumerate(mismatches) if count
        },
    }


def causal(b, h, i, j):
    return i >= j


def cpu(x):
    # Doing these in the opposite order would request float64 on MPS.
    return x.detach().cpu().double()


def fingerprint(*xs):
    """Identify the generated inputs without printing the tensors."""
    h = hashlib.sha256()
    for x in xs:
        raw = x.detach().cpu().contiguous().view(torch.uint8)
        h.update(bytes(raw.flatten().tolist()))
    return h.hexdigest()


def reference(q, k, v, masked):
    scores = (cpu(q) @ cpu(k).transpose(-1, -2)) * q.size(-1) ** -0.5
    if masked:
        future = torch.ones(64, 64, dtype=torch.bool).triu(1)
        scores = scores.masked_fill(future, -math.inf)
    return scores.softmax(-1) @ cpu(v)


def number(x):
    value = x.item()
    return value if math.isfinite(value) else str(value)


def compare(label, q, k, v, mask=None, *, constant=False):
    kwargs = {} if mask is None else {"block_mask": mask}
    eager = flex_attention(q, k, v, **kwargs)
    compiled = torch.compile(flex_attention)(q, k, v, **kwargs)
    torch.mps.synchronize()

    ref = reference(q, k, v, mask is not None)
    a, b = cpu(eager), cpu(compiled)
    if a.shape != ref.shape or b.shape != ref.shape:
        raise ValueError("Unexpected output shape")
    result = {
        "case": label,
        "qkv_sha256": fingerprint(q, k, v),
        "nonfinite": {key: int((~t.isfinite()).sum()) for key, t in
                      [("eager", a), ("compiled", b), ("cpu64", ref)]},
    }
    # Maxima can land at different positions. Print all three signed values
    # at each maximum, so neither low-precision path is treated as ground truth.
    for name, difference in [
        ("compiled_vs_eager", b - a),
        ("compiled_vs_cpu64", b - ref),
        ("eager_vs_cpu64", a - ref),
    ]:
        delta = difference.abs()
        flat = int(delta.nan_to_num(nan=math.inf, posinf=math.inf).argmax())
        row, col = divmod(flat, delta.size(-1))
        head, pos = divmod(row, delta.size(-2))
        ix = (0, head, pos, col)
        result[name] = {
            "max_abs": number(delta[ix]),
            "head_row_col": [head, pos, col],
            "eager": number(a[ix]),
            "compiled": number(b[ix]),
            "cpu64": number(ref[ix]),
        }
    if constant:
        # Every nonempty prefix has the same answer, independently of softmax.
        raw = compiled.detach().cpu().contiguous().view(torch.int16).flatten().tolist()
        wanted = v.detach().cpu().contiguous().view(torch.int16).flatten().tolist()
        result["words"] = inspect_words(raw, wanted, v.size(-1))
        exact = cpu(v)
        result["vs_exact_V"] = {
            "eager": number((a - exact).abs().max()),
            "compiled": number((b - exact).abs().max()),
            "cpu64": number((ref - exact).abs().max()),
        }
    print(json.dumps(result, allow_nan=False), flush=True)


def main():
    if not torch.backends.mps.is_available():
        raise SystemExit("This test requires a Mac with MPS available.")
    print(json.dumps({
        "torch": torch.__version__, "revision": torch.version.git_version,
        "macOS": platform.mac_ver()[0], "arch": platform.machine(),
        "python": platform.python_version(), "seed": 0,
        "fast_math_env_is_1": os.getenv("PYTORCH_MPS_FAST_MATH") == "1",
        "fallback_env_is_1": os.getenv("PYTORCH_ENABLE_MPS_FALLBACK") == "1",
    }), flush=True)

    torch.manual_seed(0)
    for width in (96, 80):
        q, k, v = [torch.randn(1, 2, 64, width, device="mps", dtype=torch.bfloat16)
                   for _ in range(3)]
        mask = None
        if width == 80:
            mask = create_block_mask(causal, B=None, H=None, Q_LEN=64,
                                     KV_LEN=64, device="mps")
        compare("plain96" if width == 96 else "causal80", q, k, v, mask)

    zeros = torch.zeros(1, 2, 64, 80, device="mps", dtype=torch.bfloat16)
    values = ((torch.arange(80, dtype=torch.float32) - 40) / 32).bfloat16()
    values = values.expand(1, 2, 64, 80).contiguous().to("mps")
    compare("constant80", zeros, zeros, values, mask, constant=True)
    compare("ones80", zeros, zeros, torch.ones_like(values), mask, constant=True)


if __name__ == "__main__":
    main()
