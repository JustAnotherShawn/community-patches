#!/usr/bin/env python3
"""Compare pre-sampling logits on the shared prefix of two #35693 runs."""

import argparse
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

# Reproduction prompt from sofianelounici, ggml-org/llama.cpp issue 35693.
PROMPT = ("A train leaves at 3pm going 60 km/h; another leaves the same station "
          "at 4pm going 80 km/h on the same track. When does the second catch up? "
          "Think step by step.")
STEPS = 700
VOCAB = 151936
ROW_BYTES = 4 * (VOCAB + 3)


def run(args, threads, directory):
    trace = directory / f"{threads}.bin"
    env = dict(os.environ, LLAMA_35693_TRACE=str(trace),
               GGML_FA_FIXED_KV_CHUNK="256" if args.mode in ("fixed", "planes") else "0",
               LLAMA_M5_KV_HEAD_MAJOR="1" if args.mode == "planes" else "0")
    cmd = [str(args.binary.resolve()), "-m", str(args.model.resolve()), "-ngl", "0",
           "-fit", "off", "-no-cnv", "--no-warmup", "-c", "4096", "--temp", "0",
           "--seed", "1", "-n", str(STEPS), "-fa", "off" if args.mode == "off" else "on",
           "-t", str(threads), "-p", PROMPT]
    if args.mode == "planes":
        cmd.append("--verbose")  # The layout activation message is hidden by default.
    print(f"Running {args.mode} with {threads} threads", flush=True)
    result = subprocess.run(cmd, env=env, capture_output=True)
    if result.returncode:
        sys.stderr.buffer.write(result.stderr)
        raise SystemExit(2)
    if args.mode == "planes" and b"M5 KV head planes active" not in result.stderr:
        raise ValueError("Head-major layout inactive. Check patch 0002 and model settings.")
    if not trace.is_file():
        raise ValueError("Missing trace. Apply trace.patch and rebuild llama-completion.")
    rows, remainder = divmod(trace.stat().st_size, ROW_BYTES)
    if remainder or not 1 <= rows <= STEPS:
        raise ValueError("Unexpected trace size. Check the model and trace.patch.")
    digest = hashlib.sha256()
    with trace.open("rb") as f:
        for block in iter(lambda: f.read(1024 * 1024), b""):
            digest.update(block)
    print(f"  {rows} rows, trace SHA-256 {digest.hexdigest()}", flush=True)
    return trace, rows, result.stdout


def compare(left, right):
    a, na, text_a = left
    b, nb, text_b = right
    first = None
    differing = 0
    flip = None
    with a.open("rb") as x, b.open("rb") as y:
        for step in range(1, min(na, nb) + 1):
            row_a, row_b = x.read(ROW_BYTES), y.read(ROW_BYTES)
            size, pos = struct.unpack_from("=ii", row_a)
            if size != VOCAB or row_a[:8] != row_b[:8]:
                raise ValueError(f"Unexpected vocabulary or context at step {step}")
            if row_a[8:-4] != row_b[8:-4]:
                differing += 1
                if first is None:
                    first = f"step {step} ({pos} tokens in context)"
            if row_a[-4:] != row_b[-4:]:
                flip = step
                break  # Subsequent inputs differ, so their logits cannot isolate threading.
    print(f"First logit difference: {first or 'none'}")
    print(f"Different logit rows on shared inputs: {differing}/{flip or min(na, nb)}")
    print(f"First sampled token difference: {flip or 'none'}")
    print(f"Identical stdout: {text_a == text_b}")
    if na != STEPS or nb != STEPS:
        print("Short run. Check for an early end-of-generation token.")
        return 2
    return int(bool(differing or flip or text_a != text_b))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path, help="llama-completion built with trace.patch")
    parser.add_argument("model", type=Path, help="Qwen3-1.7B-Q8_0.gguf")
    parser.add_argument("mode", choices=("stock", "off", "fixed", "planes"))
    parser.add_argument("--threads", type=int, nargs=2, default=(4, 8))
    args = parser.parse_args()
    if min(args.threads) < 1 or args.threads[0] == args.threads[1]:
        parser.error("Choose two different positive thread counts.")
    with tempfile.TemporaryDirectory(prefix="replay-35693-") as tmp:
        left, right = [run(args, n, Path(tmp)) for n in args.threads]
        return compare(left, right)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        sys.exit(2)
