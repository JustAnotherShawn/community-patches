"""PyTorch #210684 • local Apple Silicon diagnostic. Python 3.12, stock December 21 nightly.
Run python3 metal_probe.py. Share only the resulting .txt file after reviewing it.
No downloads, package edits or uploads. A temporary local helper
uses Apple's Metal API if the Mac already has clang++ and a compatible SDK.
"""

import argparse
import ctypes as ct
import hashlib
import json
import math
import os
import platform
import re
import struct
import subprocess
import sys
import tempfile
import time
from collections import Counter
from functools import lru_cache
from importlib.util import find_spec
from pathlib import Path

REV = "3b56baf4372ea6e955b5fd98ab75a4f7b1e15117"
VERSION = "2.17.0.dev20261221"
SHAPES = {
    (80, 80, True): "4c5793f0c740246772ed6fd3e726d88b283f5020b22988658d6c95fe47498f12",
    (96, 96, False): "47aac6acca69c20d868d2381c1c73452c6c573c8310d72e482433d73ed0d52b0",
    (96, 80, True): "5e266e12a71c770c651397838c0257eecf7e5aa98288cfa849fd376c566418a0",
    (96, 88, True): "93f29cd0f23ed88a670c29cff686860ea234774cd0437042f1cf39d0dd479d65",
    (96, 96, True): "0573e0db0dc110f1e6ab064ee08f662dfb0fd52c33e98f552e3f8912a849d425",
    (128, 64, True): "d30644b8c7138a686312f96b139b9304784dd2aef9e83b3f9f4c253e97ca7335",
    (128, 72, True): "60c587e95ebe942be3bc606e488ff71a20edefcab7d88c6028722ed26af48e28",
    (128, 80, True): "609fb9bcc9ef6a2bf126d24471341de71a1d322efe6b16c72e32e9b777a3525d",
    (128, 88, True): "4a2e600c88f7186c41139cbf78d7cb9241d83b48160523307fd14aa6b5cdfb11",
    (128, 96, True): "1aa796ff8315fac9edf5f493ce076ce5617f51055744d6fef3a2fea8167241df",
    (
        128,
        104,
        True,
    ): "ef8321032553a57cb01ade7b61ff79e36fbeb7fbae9a9c0d9698b8feacf13862",
    (
        128,
        112,
        True,
    ): "da00bd44f22abd69067ccd99a0d7995cd8b322924d207ad3fc7252950d59b185",
    (
        128,
        120,
        True,
    ): "81bd4c796b655a82dd7748f786015e3742210dfac1c7a8c66be206eed7a524de",
    (
        128,
        128,
        True,
    ): "a8930bc006d0ba9fdf14c735faeb61e3fd5b570cec74c15bc147c0bf6e3012ad",
    (64, 80, True): "f90575a0673935b5291603288f53918e09792b2fc4c379fcd90cacc25c666085",
    (80, 96, True): "f1a78f90103e55a1f7a138f8a4730c044f481aa182c999bf205ed15020000f3b",
    (95, 80, True): "99c4f3160bc7b626afc4d5598ae2a76124cd737e2e5dbda6adb814b074769554",
    (95, 96, True): "0674c1f0ed63e58c90da5add63ab6be356971d5043b58d26525782fb3a5fbf54",
    (
        128,
        64,
        False,
    ): "303ea51b3b5120ca06894c90922c9c90e3b6ec5041f8d1d7e7ac87e7f6a5b649",
    (
        128,
        72,
        False,
    ): "97c4ff8bcda5cdbbba855b11531c22ee209ba79c23a710a862f5fc97ba5eedc8",
    (
        128,
        80,
        False,
    ): "cafd361541a72791fa74f5930a65ab09f4a535a81f66bd26cb1fec51e73727ea",
    (
        128,
        88,
        False,
    ): "c0e3774c3db3ccdd433196450b5bb195c88c13b4d417cb13f1ea5b027d12c473",
    (
        128,
        96,
        False,
    ): "a8a27b9a3aa0009c20c17abf9445ad54b04e7d0e694432f4e188c3903781ec3d",
    (
        128,
        104,
        False,
    ): "c9aff05fb7af7792ddac9394c4f4efd5e2cf3bfcc1484f98090de15d59c89c7c",
    (
        128,
        112,
        False,
    ): "384a287e758bf303e2f170b0d80f75d92dcd727dac3eff55fc2a7483ad5d681b",
    (
        128,
        120,
        False,
    ): "2ad949741d00e2902b923c0dd1550546fc357875e7a967ea8f2daf2fb084dffa",
    (
        128,
        128,
        False,
    ): "a186be40588e3cfc139b076ad4fd6e95c1676c03c3ea128af4011c76951284cb",
    (64, 80, False): "9afaeb29af93d9b9213d41f3e3a4586f9698140bda3bc784b65b0c730b1fb8b5",
    (80, 80, False): "c7f0e33c06f7183b116a720306c760b609b959b2d2cda2478a9794e32f5e34c7",
    (80, 96, False): "9004d228259cc04f881828a470394bdd11d6c9b834610026c00ef7d724db45ee",
    (96, 80, False): "cc0b3a23c581bd433660ace9a2b27be3e9370fc560ea0de11e9a49cd2fd6f226",
    (96, 88, False): "b168dcab040ea3903150a99e8801e2aa7980257ddd74fabe45a379f616c42c00",
    (95, 80, False): "13db514c0d8f3ca22c2fe1c63ace298136881943a690ce9a9f4cd7db59c3717b",
    (95, 96, False): "b11f9c5a10ed9749d3f24f332fd7a8ed70133674fce8213b76ca7e4ad882abad",
}
PRIMARY = list(SHAPES)[:5]
KINDS = ("ones", "tags", "mix", "cancel")
NATIVE_SOURCE = r"""// Local PyTorch #210684 isolation check. One fixed synthetic geometry.
// Use Apple's runtime compiler and direct MTLBuffers. Reuse each pipeline
// for all data, strides and repetitions, with the same buffer for Q and K.
#import <Metal/Metal.h>
#import <Foundation/Foundation.h>
#include <cstdint>
#include <cstring>
#include <cstdio>
static id<MTLDevice> dev;
static id<MTLComputePipelineState> pipeline;
static id<MTLCommandQueue> queue;

extern "C" int prepare(const char *src, uint64_t *info) {
    @autoreleasepool {
        pipeline = nil;
        if (!dev) dev = MTLCreateSystemDefaultDevice();
        if (!dev) return 10;
        if (!queue) queue = [dev newCommandQueue];
        if (!queue) return 11;
        MTLCompileOptions *options = [MTLCompileOptions new];
        if (@available(macOS 26.0,*)) options.languageVersion = (MTLLanguageVersion)(4 << 16);
        else return 12;
        options.mathMode = MTLMathModeSafe;
        options.mathFloatingPointFunctions = MTLMathFloatingPointFunctionsPrecise;
        NSError *err = nil;
        id<MTLLibrary> lib = [dev newLibraryWithSource:[NSString stringWithUTF8String:src] options:options error:&err];
        if (!lib) { fprintf(stderr, "%s\n", err.localizedDescription.UTF8String); return 13; }
        id<MTLFunction> f = [lib newFunctionWithName:@"flex_attn_fwd"];
        if (!f) return 14;
        pipeline = [dev newComputePipelineStateWithFunction:f error:&err];
        if (!pipeline) { fprintf(stderr, "%s\n", err.localizedDescription.UTF8String); return 15; }
        info[0]=pipeline.threadExecutionWidth;
        info[1]=pipeline.maxTotalThreadsPerThreadgroup;
        info[2]=pipeline.staticThreadgroupMemoryLength;
        if (info[0]!=32 || info[1]<32) return 16;
        return 0;
    }
}
extern "C" const char *chip() { return dev ? dev.name.UTF8String : "none"; }
extern "C" int dispatch_case(const int64_t *p, int count, const uint16_t *v, int dv, uint16_t *out) {
    @autoreleasepool {
        if (!pipeline || (count!=34 && count!=41) || !v || !out || !p) return 20;
        auto q = p[8], vp = p[16], op = p[20];
        if ((q!=80 && q!=96) || (dv!=80 && dv!=88 && dv!=96) ||
            vp<dv || op<dv || vp>112 || op>112) return 21;
        const auto opts=MTLResourceStorageModeShared;
        id<MTLBuffer> z=[dev newBufferWithLength:128*q*2 options:opts];
        id<MTLBuffer> values=[dev newBufferWithBytes:v length:128*vp*2 options:opts];
        id<MTLBuffer> dest=[dev newBufferWithBytes:out length:128*op*2 options:opts];
        id<MTLBuffer> params=[dev newBufferWithBytes:p length:count*8 options:opts];
        if (!z || !values || !dest || !params) return 22;
        memset(z.contents,0,z.length);
        id<MTLCommandBuffer> cb=[queue commandBuffer];
        id<MTLComputeCommandEncoder> enc=[cb computeCommandEncoder];
        if (!enc) return 23;
        [enc setComputePipelineState:pipeline];
        [enc setBuffer:dest offset:0 atIndex:0];
        [enc setBuffer:z offset:0 atIndex:1];
        [enc setBuffer:z offset:0 atIndex:2];
        [enc setBuffer:values offset:0 atIndex:3];
        for(int i=4;i<(count==41?8:6);++i) {
            int32_t x=(i==4);
            id<MTLBuffer> b=[dev newBufferWithBytes:&x length:4 options:opts];
            if (!b) return 24;
            [enc setBuffer:b offset:0 atIndex:i];
        }
        [enc setBuffer:params offset:0 atIndex:(count==41?8:6)];
        [enc dispatchThreads:MTLSizeMake(64,2,1) threadsPerThreadgroup:MTLSizeMake(32,1,1)];
        [enc endEncoding];
        [cb commit]; [cb waitUntilCompleted];
        if(cb.status!=MTLCommandBufferStatusCompleted) {
            fprintf(stderr,"%s\n",cb.error.localizedDescription.UTF8String); return 25;
        }
        memcpy(out,dest.contents,dest.length);
        return 0;
    }
}
"""


def sha(b):
    return hashlib.sha256(b).hexdigest()


def emit(**obj):
    print(
        "PROBE " + json.dumps(obj, separators=(",", ":"), allow_nan=False), flush=True
    )


def failed(where, err, **fields):
    emit(
        problem=where,
        exception=type(err).__name__
        if type(err).__name__
        in {
            "ValueError",
            "TypeError",
            "AssertionError",
            "OSError",
            "RuntimeError",
            "ImportError",
            "FileNotFoundError",
            "AttributeError",
            "SyntaxError",
            "TimeoutExpired",
            "CalledProcessError",
            "IndexError",
            "NotImplementedError",
            "KeyError",
            "ModuleNotFoundError",
        }
        else "Error",
        **fields,
    )


def params(q, vp, op, mask):
    def stride(d):
        return [128 * d, 64 * d, d, 1]

    block = 128 if mask else 1 << 30
    return (
        [1, 1, 2, 2, 64, 64]
        + 2 * stride(q)
        + stride(vp)
        + stride(op)
        + [block]
        + [1] * 10
        + [block]
        + [1] * 7 * mask
    )


def bf(w):
    return struct.unpack(">f", struct.pack(">HH", w, 0))[0]


def half(x):
    return int.from_bytes(struct.pack(">e", x), "big")


def f32(x):
    return struct.unpack(">f", struct.pack(">f", x))[0]


def rounded(x):
    top, rest = struct.unpack(">HH", struct.pack(">f", x))
    return top + int(rest > 32768 or (rest == 32768 and top % 2))


def base(c):
    return 0x3F00 + (c + 61) % 128


def source_word(kind, h, n, c):
    if kind == "ones":
        return 0x3F80
    if kind == "tags":
        return 0x3F80 + c
    if kind == "cancel":
        return (0x3F80, 0x3980, 0xBF80, 0)[n % 4]
    # Keys in groups of four; opposite ratios in the two heads.
    return base(c) + int((n % 4 == 3) ^ bool(h))


@lru_cache(None)
def expectations(kind, h, c):
    if kind == "cancel":
        return 0x3880, 0x0400, 0x0400
    if kind != "mix":
        w = source_word(kind, h, 0, c)
        return w, half(bf(w)), half(bf(w))
    lo = base(c)
    x = bf(lo) + (bf(lo + 1) - bf(lo)) * (1 + 2 * h) / 4
    w = rounded(x)
    return w, half(x), half(bf(w))


def prepare_inputs(d, vp, kind):
    return [
        source_word(kind, h, n, c) if c < d else 0x42FD
        for h in range(2)
        for n in range(64)
        for c in range(vp)
    ]


def reduce_shader(src, mask):
    # Retain the same output expression, values, indexing and grid. No torch
    # includes, Q/K products, softmax or shared memory. All weights are one.
    a = src.index("    threadgroup bfloat Q_tg")
    b = src.rindex("    if (active) {")
    stop = "m_idx + 1" if mask else "(int)N_KV"
    return (
        src[:a].replace("#include <c10/metal/utils.h>", "")
        + """
    float row_sum = 0.0f;
    float o_acc[D_V];
    for (int d=0; d<D_V; ++d) o_acc[d]=0.0f;
    if (active) {
        for (int n=0; n<"""
        + stop
        + """; ++n) {
            row_sum += 1.0f;
            for (int d=0; d<D_V; ++d)
                o_acc[d] += float(V[b_kv*stride_vz + hkv_idx*stride_vh + n*stride_vn + d*stride_vk]);
        }
    }
"""
        + src[b:]
    )


def variants(src, mask, embed):
    yield "original", embed(src)
    yield "no_headers", src.replace("#include <c10/metal/utils.h>", "")
    yield "mean_only", reduce_shader(src, mask)
    new = src.replace(
        "long out_base =",
        "const float inv_row_sum = 1.0f / row_sum;\n        long out_base =",
    )
    yield (
        "reciprocal",
        embed(new.replace("o_acc[d] / row_sum", "o_acc[d] * inv_row_sum")),
    )


def layouts(d, variant):
    pad = d + 8
    yield d, d
    if variant == "original":
        yield pad, d
        yield d, pad
        yield pad, pad


def complete_row(mask, kind, r):
    # No ambiguous ties. Causal mix and cancellation are scored every fourth row.
    return not mask or kind not in ("mix", "cancel") or r % 4 == 3


def exact_value(kind, h, c):
    if kind == "mix":
        lo = base(c)
        return bf(lo) + (bf(lo + 1) - bf(lo)) * (1 + 2 * h) / 4
    return bf(expectations(kind, h, c)[0])


def measure(out, d, op, mask, kind, wide=False):
    counts = Counter()
    columns = {}
    samples = []
    watched = {}
    pad_changes = unwritten = 0
    sentinel = 0x55AA if not wide else 0x7FC00000
    for h in range(2):
        for r in range(64):
            off = (h * 64 + r) * op
            pad_changes += sum(x != sentinel for x in out[off + d : off + op])
            unwritten += out[off : off + d].count(sentinel)
            if not complete_row(mask, kind, r):
                continue
            for c in range(d):
                x = out[off + c]
                w, direct, late = expectations(kind, h, c)
                if wide:
                    w = int.from_bytes(
                        struct.pack(">f", exact_value(kind, h, c)), "big"
                    )
                    label = "fp32" if x == w else "other"
                else:
                    label = (
                        "bf16"
                        if x == w
                        else "fp16"
                        if x == direct
                        else "bf16_then_fp16"
                        if x == late
                        else "other"
                    )
                counts[label] += 1
                if x != w:
                    if c not in columns and len(samples) < 16:
                        samples.append(
                            [h, r, c, hex(x), hex(w)]
                            + ([] if wide else [hex(direct), hex(late)])
                        )
                    columns.setdefault(c, Counter())[label] += 1
                if r in (0, 63) and c in (d - 32, d - 31, d - 30, 66, 68, 69):
                    watched.setdefault(f"h{h}r{r}", {})[c] = hex(x)
    return dict(
        counts=counts,
        columns=columns,
        first=samples,
        watch=watched,
        padding_changes=pad_changes,
        unwritten=unwritten,
    )


def score(launch, key, kind, vp, op, wide=False):
    d, m = key[1:3]
    a = launch()
    b = launch()
    assert len(a) == len(b) == 128 * op
    res = measure(a, d, op, m, kind, wide)
    changed = sum(x != y for x, y in zip(a, b))
    if changed:
        res["repeat"] = measure(b, d, op, m, kind, wide)
        i = next(i for i, (x, y) in enumerate(zip(a, b)) if x != y)
        res["first_change"] = [
            i // (64 * op),
            (i // op) % 64,
            i % op,
            hex(a[i]),
            hex(b[i]),
        ]
    emit(test=[*key, kind, vp, op], repeat_changes=changed, **res)


def self_test():
    possible = set()
    for w in range(65536):
        v = bf(w)
        if not math.isfinite(v):
            continue
        try:
            possible.add(half(v))
        except OverflowError:
            pass
    assert 0x3BFA not in possible
    assert half(0.9970649173723606) == 0x3BFA
    assert expectations("mix", 0, 66) == (0x3F7F, 0x3BFA, 0x3BF8)
    n = 0
    for kind in KINDS:
        for h in range(2):
            for c in range(128):
                w, x, y = expectations(kind, h, c)
                if kind == "mix":
                    assert x not in possible and w != x != y
                total = 0.0
                for r in range(64):
                    total = f32(total + bf(source_word(kind, h, r, c)))
                    if not complete_row(True, kind, r):
                        continue
                    answer = f32(total / (r + 1))
                    assert exact_value(kind, h, c) == answer
                    assert (
                        rounded(answer),
                        half(answer),
                        half(bf(rounded(answer))),
                    ) == (w, x, y)
                    assert rounded(f32(total * f32(1 / (r + 1)))) == w
                    n += 1
    for mask in (False, True):
        for i, label in enumerate(("bf16", "fp16", "bf16_then_fp16")):
            trial = [
                expectations("mix", h, c)[i] if c < 96 else 0x55AA
                for h in range(2)
                for _ in range(64)
                for c in range(104)
            ]
            res = measure(trial, 96, 104, mask, "mix")
            assert res["counts"] == {label: 96 * (32 if mask else 128)}
            trial[96] = 0
            assert measure(trial, 96, 104, mask, "mix")["padding_changes"] == 1
    return n


def pinned_root():
    spec = find_spec("torch")
    if not spec or not spec.origin:
        raise ImportError("Missing PyTorch")
    return Path(spec.origin).parent


def expander(root):
    # Same include expansion as the pinned torch.mps.compile_shader.
    include = root / "include"

    def expand(lines, seen):
        for i, line in enumerate(lines):
            if line.startswith("#pragma once"):
                lines[i] = ""
                continue
            hit = re.match(r'^\s*#include\s*[<"]([^>"]+)[>"]', line)
            if not hit:
                continue
            p = include / hit[1]
            if not p.is_file():
                continue
            if p in seen:
                lines[i] = ""
                continue
            seen.add(p)
            lines[i] = expand(p.read_text().splitlines(keepends=True), seen)
        return "".join(lines)

    return lambda src: expand([s + "\n" for s in src.split("\n")], set())


def experiments(src, m, primary):
    # No changes to the installed PyTorch files. Compile each variant separately.
    if not primary:
        yield "original", src
        new = src.replace(
            "long out_base =",
            "const float inv_row_sum = 1.0f / row_sum;\n        long out_base =",
        )
        yield "reciprocal", new.replace("o_acc[d] / row_sum", "o_acc[d] * inv_row_sum")
        return
    yield from variants(src, m, lambda x: x)
    a = "device bfloat* out"
    b = "bfloat(o_acc[d] / row_sum);"
    assert src.count(a) == src.count(b) == 1
    yield "fp32", src.replace(a, "device float* out").replace(b, "o_acc[d] / row_sum;")
    # Explicit ties-to-even bit rounding for the finite inputs in this test.
    # The integer path is diagnostic only. It is not a production NaN policy.
    lhs = "out[out_base + (long)d * stride_ok] = " + b
    assert src.count(lhs) == 1
    yield (
        "integer",
        src.replace(a, "device ushort* out").replace(
            lhs,
            """{
                uint bits = as_type<uint>(o_acc[d] / row_sum);
                uint rounded = bits + 0x7fffu + ((bits >> 16) & 1u);
                out[out_base + (long)d * stride_ok] = ushort(rounded >> 16);
            }""",
        ),
    )


def native_sources():
    root = pinned_root()
    embed = expander(root)
    for shape in PRIMARY:
        m = shape[2]
        path = Path(os.environ["METAL_PROBE_WORKDIR"]) / (SHAPES[shape] + ".metal")
        if not path.is_file():
            emit(problem="missing_captured_source", shape=shape)
            continue
        raw = path.read_text()
        if sha(raw.encode()) != SHAPES[shape]:
            raise ValueError("Source did not match the pinned digest")
        for name, src in variants(raw, m, embed):
            yield (*shape, "metal", name), src


def native_stage():
    # Isolated process. Check each captured shader against its pinned digest.
    # Metal buffers and dispatch here are independent of torch and Inductor.
    if subprocess.run(
        ["/usr/bin/xcode-select", "-p"], capture_output=True, check=False
    ).returncode:
        emit(problem="no_developer_tools")
        return
    with tempfile.TemporaryDirectory() as tmp:
        source = Path(tmp) / "host.mm"
        dest = Path(tmp) / "host.dylib"
        source.write_text(NATIVE_SOURCE)
        cmd = [
            "/usr/bin/xcrun",
            "--sdk",
            "macosx",
            "clang++",
            "-fobjc-arc",
            "-std=c++17",
            "-O2",
            "-dynamiclib",
            "-framework",
            "Foundation",
            "-framework",
            "Metal",
            str(source),
            "-o",
            str(dest),
        ]
        compiled = subprocess.run(cmd, capture_output=True, timeout=90, check=False)
        if compiled.returncode:
            emit(problem="native_build", code=compiled.returncode)
            return
        lib = ct.CDLL(str(dest))
        lib.prepare.argtypes = [ct.c_char_p, ct.c_void_p]
        lib.dispatch_case.argtypes = [
            ct.c_void_p,
            ct.c_int,
            ct.c_void_p,
            ct.c_int,
            ct.c_void_p,
        ]
        lib.chip.restype = ct.c_char_p
        for key, src in native_sources():
            q, d, m, _, name = key
            info = (ct.c_uint64 * 3)()
            err = lib.prepare(src.encode(), info)
            if err:
                emit(problem="native_prepare", program=key, code=err)
                if err in (10, 11, 12):
                    return
                continue
            gpu = lib.chip().decode()
            emit(
                program=key,
                chip=gpu
                if re.fullmatch(r"Apple M[0-9]+( (Pro|Max|Ultra))?", gpu)
                else "Apple GPU",
                source=sha(src.encode()),
                pipeline=list(info),
            )
            for vp, op in layouts(d, name):
                p = params(q, vp, op, m)
                assert len(p) == 34 + 7 * m
                pv = (ct.c_int64 * len(p))(*p)
                for kind in KINDS:
                    v = (ct.c_uint16 * (128 * vp))(*prepare_inputs(d, vp, kind))

                    def launch(op=op, pv=pv, p=p, v=v, d=d):
                        out = (ct.c_uint16 * (128 * op))(*([0x55AA] * (128 * op)))
                        rc = lib.dispatch_case(pv, len(p), v, d, out)
                        if rc:
                            raise RuntimeError("dispatch failed")
                        return list(out)

                    try:
                        score(launch, key, kind, vp, op)
                    except Exception as exc:
                        failed("native_case", exc, case=[*key, kind, vp, op])


def causal(b, h, q, k):
    return q >= k


def torch_stage():
    import torch
    from torch._inductor.runtime import runtime_utils as ru
    from torch.nn.attention.flex_attention import create_block_mask, flex_attention

    if not torch.backends.mps.is_available():
        emit(problem="mps_unavailable")
        return
    if torch.version.git_version != REV or torch.__version__ != VERSION:
        emit(problem="different_torch_revision")
        return
    mask = create_block_mask(causal, B=None, H=None, Q_LEN=64, KV_LEN=64, device="mps")
    original = ru.compile_mps_shader
    seen = []

    def observe(src, *args, **kwargs):
        if "kernel void flex_attn_fwd" in src:
            seen.append(src)
            digest = sha(src.encode())
            if digest in {SHAPES[s] for s in PRIMARY}:
                folder = Path(os.environ["METAL_PROBE_WORKDIR"])
                path = folder / (digest + ".metal")
                if not path.exists():
                    path.write_text(src)
        return original(src, *args, **kwargs)

    def words(t, wide=False):
        assert t.is_contiguous()
        signed = torch.int32 if wide else torch.int16
        bitmask = 0xFFFFFFFF if wide else 0xFFFF
        return [x & bitmask for x in t.detach().cpu().view(signed).flatten().tolist()]

    def make_v(d, vp, kind):
        raw = prepare_inputs(d, vp, kind)
        signed = [x if x < 32768 else x - 65536 for x in raw]
        v = (
            torch.tensor(signed, dtype=torch.int16)
            .view(torch.bfloat16)
            .reshape(1, 2, 64, vp)
            .to("mps")
        )
        assert words(v) == raw
        return v

    emitted = {}
    # Capture the unmodified shader and compare stock before any variants.
    ru.compile_mps_shader = observe
    try:
        for shape, digest in SHAPES.items():
            q, d, m = shape
            key = (*shape, "inductor", "original")
            try:
                torch.compiler.reset()
                seen.clear()
                f = torch.compile(flex_attention, fullgraph=True, dynamic=False)
                kwargs = {"block_mask": mask} if m else {}
                z = torch.zeros((1, 2, 64, q), device="mps", dtype=torch.bfloat16)
                for kind in KINDS:
                    v = make_v(d, d, kind)

                    def launch(f=f, z=z, v=v, kwargs=kwargs):
                        t = f(z, z, v, **kwargs)
                        assert t.shape == v.shape and t.dtype == torch.bfloat16
                        return words(t)

                    score(launch, key, kind, d, d)
                if len(seen) != 1 or sha(seen[0].encode()) != digest:
                    emit(
                        problem="different_source",
                        program=key,
                        observed=[sha(s.encode()) for s in seen],
                    )
                    continue
                emitted[shape] = seen[0]
                emit(program=key, source=digest)
            except Exception as exc:
                failed("inductor_shape", exc, program=key)
    finally:
        ru.compile_mps_shader = original

    # Replay the exact captured source through MPS without torch.compile. Use
    # runtime scalar pitches so padding cannot cause recompilation.
    for shape, src in emitted.items():
        q, d, m = shape
        z = torch.zeros((1, 2, 64, q), device="mps", dtype=torch.bfloat16)
        sparse = [
            torch.tensor([x], dtype=torch.int32, device="mps")
            for x in ([1, 0, 0, 0] if m else [1, 0])
        ]
        for name, code in experiments(src, m, shape in PRIMARY):
            if shape not in PRIMARY and name not in ("original", "reciprocal"):
                continue
            key = (*shape, "mps", name)
            try:
                fn = torch.mps.compile_shader(code)
                emit(program=key, source=sha(code.encode()))
                wide = name == "fp32"
                for vp, op in layouts(d, name):
                    if shape not in PRIMARY and (vp != d or op != d):
                        continue
                    p = torch.tensor(
                        params(q, vp, op, m), device="mps", dtype=torch.int64
                    )
                    for kind in KINDS:
                        v = make_v(d, vp, kind)

                        def launch(
                            wide=wide,
                            op=op,
                            fn=fn,
                            z=z,
                            v=v,
                            p=p,
                            sparse=sparse,
                            name=name,
                        ):
                            if wide:
                                dest = torch.full(
                                    (1, 2, 64, op),
                                    float("nan"),
                                    dtype=torch.float32,
                                    device="mps",
                                )
                            else:
                                dest = torch.full(
                                    (1, 2, 64, op),
                                    0x55AA,
                                    dtype=torch.int16,
                                    device="mps",
                                )
                                if name != "integer":
                                    dest = dest.view(torch.bfloat16)
                            fn.flex_attn_fwd(
                                dest,
                                z,
                                z,
                                v,
                                *sparse,
                                p,
                                threads=[64, 2, 1],
                                group_size=[32, 1, 1],
                            )
                            return words(dest, wide)

                        score(launch, key, kind, vp, op, wide)
            except Exception as exc:
                failed("mps_variant", exc, program=key)


def inventory():
    programs = set()
    tests = set()
    for shape in SHAPES:
        for path, names in [
            ("inductor", ["original"]),
            (
                "mps",
                ["original", "reciprocal"]
                + (
                    ["no_headers", "mean_only", "fp32", "integer"]
                    if shape in PRIMARY
                    else []
                ),
            ),
            (
                "metal",
                ["original", "no_headers", "mean_only", "reciprocal"]
                if shape in PRIMARY
                else [],
            ),
        ]:
            for name in names:
                key = (*shape, path, name)
                programs.add(key)
                d = shape[1]
                for vp, op in layouts(d, name):
                    if (shape not in PRIMARY or path == "inductor") and (
                        vp != d or op != d
                    ):
                        continue
                    for kind in KINDS:
                        tests.add((*key, kind, vp, op))
    return programs, tests


def tally(records):
    programs, tests = inventory()
    seen = set()
    done = set()
    stats = {}
    errors = []
    for r in records:
        if "problem" in r:
            errors.append(r["problem"])
        elif "test" in r:
            test = tuple(r["test"])
            if test not in tests or test in done:
                raise ValueError("Unexpected test")
            done.add(test)
            q, d, m, path, name, kind, vp, op = test
            total = sum(r["counts"].values())
            if total != d * (32 if m and kind in ("mix", "cancel") else 128):
                raise ValueError("Incomplete record")
            good = r["counts"].get("fp32" if name == "fp32" else "bf16", 0)
            if total - good != sum(sum(col.values()) for col in r["columns"].values()):
                raise ValueError("Column count mismatch")
            group = stats.setdefault(path + "/" + name, Counter())
            group.update(
                tests=1,
                words=total,
                wrong=total - good,
                changes=r["repeat_changes"],
                padding=r["padding_changes"],
                unwritten=r["unwritten"],
            )
        elif "program" in r:
            key = tuple(r["program"])
            if key not in programs or key in seen:
                raise ValueError("Unexpected program")
            seen.add(key)
            if key[3] != "metal" and key[4] == "original":
                assert r["source"] == SHAPES[key[:3]]
    return dict(
        complete=seen == programs and done == tests and not errors,
        programs=len(seen),
        trials=len(done),
        missing=len(tests - done),
        errors=dict(Counter(errors)),
        results=stats,
    )


def run_stage(label, tmp):
    env = os.environ.copy()
    for k in (
        "PYTORCH_MPS_FAST_MATH",
        "PYTORCH_ENABLE_MPS_FALLBACK",
        "PYTORCH_MPS_METAL_VERSION",
    ):
        env.pop(k, None)
    env.update(
        TORCHINDUCTOR_FORCE_DISABLE_CACHES="1",
        # Inductor replaces its own cache location when caches are disabled.
        # Keep the five captured sources outside that changing directory.
        METAL_PROBE_WORKDIR=tmp,
        TORCHINDUCTOR_CACHE_DIR=str(Path(tmp) / "inductor"),
        TORCHINDUCTOR_COMPILE_THREADS="1",
        PYTHONDONTWRITEBYTECODE="1",
    )
    # Never copy terminal output, tracebacks, paths or environment strings into the attachment.
    rows = []
    proc = subprocess.Popen(
        [sys.executable, "-B", str(Path(__file__).resolve()), "--stage", label],
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        text=True,
        env=env,
    )
    for line in proc.stdout:
        if line.startswith("PROBE "):
            row = json.loads(line[6:])
            rows.append(row)
            if "test" in row and sum("test" in r for r in rows) % 100 == 0:
                print(
                    "  ", sum("test" in r for r in rows), "checks completed", flush=True
                )
    rc = proc.wait()
    if rc:
        rows.append(dict(problem=label + "_exit", code=rc))
    return rows


def main():
    if not __debug__:
        raise SystemExit("Run without -O so all checks are active.")
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--self-test", action="store_true")
    ap.add_argument("--verify", type=Path, metavar="REPORT")
    ap.add_argument("--stage", choices=["torch", "native"], help=argparse.SUPPRESS)
    args = ap.parse_args()
    if args.stage:
        if not os.environ.get("METAL_PROBE_WORKDIR"):
            raise SystemExit("Use the main command")
        try:
            (native_stage if args.stage == "native" else torch_stage)()
        except Exception as exc:
            failed(args.stage + "_stage", exc)
        return
    if args.verify:
        data = json.loads(args.verify.read_text())
        summary = tally(data["records"])
        if data["summary"] != summary:
            raise SystemExit("Summary differs from the recorded checks")
        print(json.dumps(summary, indent=2))
        return
    checks = self_test()
    programs, tests = inventory()
    if args.self_test:
        print(
            "CPU checks passed",
            checks,
            "planned programs",
            len(programs),
            "trials",
            len(tests),
        )
        return
    if (
        platform.system() != "Darwin"
        or platform.machine() != "arm64"
        or int(platform.mac_ver()[0].split(".")[0]) < 26
    ):
        raise SystemExit(
            "Use an Apple Silicon Mac with macOS 26+ and the original Python environment."
        )
    try:
        root = pinned_root()
        template = root / "_inductor/codegen/metal_flex_attention_template.py"
        original = (
            sha(template.read_bytes())
            == "319cade4f004d4f6879ce7e00b3cc16e9be6789a7ca47f0133c4420ca577c867"
        )
    except (ImportError, OSError):
        raise SystemExit(
            "Use the Python environment from the original width_words.py run."
        )
    if not original:
        raise SystemExit(
            "Expected unmodified torch 2.17.0.dev20261221. No files changed."
        )
    build = subprocess.check_output(
        ["/usr/bin/sw_vers", "-buildVersion"], text=True
    ).strip()
    report = dict(
        format=1,
        probe=sha(Path(__file__).read_bytes()),
        python=platform.python_version(),
        macOS=platform.mac_ver()[0],
        build=build if re.fullmatch("[0-9A-Za-z]+", build) else "unknown",
        target_torch=VERSION,
        target_revision=REV,
        cache_disabled=True,
        cpu_checks=checks,
        native_options=["Metal 4.0", "safe", "precise"],
        records=[],
    )
    file = Path("metal-210684-" + time.strftime("%Y%m%d-%H%M%S") + ".txt")
    with file.open("x", encoding="utf-8") as out, tempfile.TemporaryDirectory() as tmp:
        for label in ("torch", "native"):
            print("Starting", label, "checks. Synthetic inputs only.", flush=True)
            try:
                report["records"].extend(run_stage(label, tmp))
            except Exception:
                report["records"].append(dict(problem=label + "_driver"))
            report["summary"] = tally(report["records"])
            out.seek(0)
            json.dump(report, out, separators=(",", ":"), allow_nan=False)
            out.truncate()
            out.flush()
    summary = report["summary"]
    print(
        "Complete" if summary["complete"] else "Partial",
        summary["trials"],
        "of",
        len(tests),
        "checks.",
    )
    print(
        "Unexpected words on first pass",
        sum(s["wrong"] for s in summary["results"].values()),
    )
    if summary["errors"]:
        print("Incomplete stages", summary["errors"])
    print("Review and attach only", file.name, "(partial results are useful too).")


if __name__ == "__main__":
    main()
