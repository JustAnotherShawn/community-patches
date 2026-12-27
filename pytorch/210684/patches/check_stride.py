"""Compare stock Inductor to one local patch, in two temporary Python processes.
Pinned PyTorch 2.17.0.dev20261221 on Apple Silicon. No wheel edits or uploads.
"""

import argparse
import hashlib
import importlib.util
import os
import subprocess
import sys
import tempfile
from pathlib import Path

FILES = {
    "torch._inductor.codegen.metal_flex_attention_template": "319cade4f004d4f6879ce7e00b3cc16e9be6789a7ca47f0133c4420ca577c867",
    "torch._inductor.kernel.flex.flex_mps": "3e5fdeb4fdd6ab83a4796f2f1d90107d9de6ffa17135d81885104fbbdf108b6f",
}
PATCHES = {
    "known-stride": "8963250244ffa207141711eb6c7fea4f3ec46f4c43c3cfd1d09eee2b831dbade",
    "reciprocal": "bb24a6c53cbe949e23acadb13d7c39b5d325dce83987a99e758cdd3afb689506",
}
SHAPES = {
    (80, 80, True): "4c5793f0c740246772ed6fd3e726d88b283f5020b22988658d6c95fe47498f12",
    (96, 96, False): "47aac6acca69c20d868d2381c1c73452c6c573c8310d72e482433d73ed0d52b0",
    (96, 80, True): "5e266e12a71c770c651397838c0257eecf7e5aa98288cfa849fd376c566418a0",
    (96, 88, True): "93f29cd0f23ed88a670c29cff686860ea234774cd0437042f1cf39d0dd479d65",
    (96, 96, True): "0573e0db0dc110f1e6ab064ee08f662dfb0fd52c33e98f552e3f8912a849d425",
}


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def setup(folder, mode):
    spec = importlib.util.find_spec("torch")
    require(spec and spec.origin, "Install the original pinned nightly first")
    base = Path(spec.origin).parent.parent
    files = {}
    for name, digest in FILES.items():
        rel = Path(*name.split(".")).with_suffix(".py")
        data = (base / rel).read_bytes()
        require(
            hashlib.sha256(data).hexdigest() == digest, "Expected unmodified nightly"
        )
        files[name] = folder / rel
        files[name].parent.mkdir(parents=True, exist_ok=True)
        files[name].write_bytes(data)
    if mode != "stock":
        patch = Path(__file__).with_name(mode + ".patch").read_bytes()
        require(hashlib.sha256(patch).hexdigest() == PATCHES[mode], "Unexpected patch")
        subprocess.run(["git", "apply", "-"], input=patch, cwd=folder, check=True)

    class Overlay:
        def find_spec(self, fullname, path=None, target=None):
            if fullname in files:
                return importlib.util.spec_from_file_location(fullname, files[fullname])
            return None

    finder = Overlay()
    for name in files:
        finder.find_spec(name).loader.get_code(name)
    sys.meta_path.insert(0, finder)
    return files


def verify(shader, mode, digest):
    if mode != "stock":
        require(
            hashlib.sha256(shader.encode()).hexdigest() != digest,
            "Stock shader emitted by patched run",
        )
    if mode == "known-stride":
        require(shader.count("out[out_base + (long)d]") == 1, "Missing unit store")
        shader = shader.replace(
            "out[out_base + (long)d]", "out[out_base + (long)d * stride_ok]"
        )
    if mode == "reciprocal":
        require(shader.count("o_acc[d] * inv_row_sum") == 1, "Missing reciprocal store")
        shader = shader.replace(
            "const float inv_row_sum = 1.0f / row_sum;\n        ", ""
        )
        shader = shader.replace("o_acc[d] * inv_row_sum", "o_acc[d] / row_sum")
    require(
        hashlib.sha256(shader.encode()).hexdigest() == digest,
        "Unexpected shader source",
    )


def causal(b, h, q, k):
    return q >= k


def test(mode, files):
    import torch
    from torch._inductor.runtime import runtime_utils as ru
    from torch.nn.attention.flex_attention import create_block_mask, flex_attention

    require(torch.backends.mps.is_available(), "MPS unavailable")
    require(
        torch.version.git_version == "3b56baf4372ea6e955b5fd98ab75a4f7b1e15117",
        "Wrong revision",
    )
    mask = create_block_mask(causal, B=None, H=None, Q_LEN=64, KV_LEN=64, device="mps")
    compile_shader = ru.compile_mps_shader
    seen = []

    def observe(src, *args, **kwargs):
        if "kernel void flex_attn_fwd" in src:
            seen.append(src)
        return compile_shader(src, *args, **kwargs)

    ru.compile_mps_shader = observe
    wrong = 0
    for (q, d, masked), digest in SHAPES.items():
        torch.compiler.reset()
        seen.clear()
        f = torch.compile(flex_attention, fullgraph=True, dynamic=False)
        z = torch.zeros((1, 2, 64, q), device="mps", dtype=torch.bfloat16)
        for kind in ("ones", "tags"):
            # Zero scores, constant V across keys. Each output must reproduce V.
            raw = torch.full((1, 2, 64, d), 0x3F80, dtype=torch.int16)
            if kind == "tags":
                raw += torch.arange(d, dtype=torch.int16)
            v = raw.view(torch.bfloat16).to("mps")
            out = f(z, z, v, **({"block_mask": mask} if masked else {}))
            require(
                out.shape == v.shape and out.dtype == v.dtype and out.stride(-1) == 1,
                "Invalid output layout",
            )
            bad = out.cpu().view(torch.int16) != raw
            n = int(bad.sum())
            wrong += n
            cols = bad.reshape(-1, d).any(0).nonzero().flatten().tolist()
            print(
                mode,
                q,
                d,
                "causal" if masked else "plain",
                kind,
                "bad",
                n,
                "columns",
                cols,
            )
        require(len(seen) == 1, "Expected one captured shader")
        verify(seen[0], mode, digest)
    for name, path in files.items():
        require(Path(sys.modules[name].__file__) == path, "Unexpected module origin")
    return wrong


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--reciprocal", action="store_true", help="Test reciprocal.patch instead"
    )
    parser.add_argument(
        "--offline",
        action="store_true",
        help="Check file hashes, patch application and Python syntax only",
    )
    parser.add_argument("--child", choices=["stock", *PATCHES], help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.child:
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            files = setup(folder, args.child)
            if args.offline:
                print(args.child, "offline checks passed")
                return
            os.environ.update(
                TORCHINDUCTOR_FORCE_DISABLE_CACHES="1",
                TORCHINDUCTOR_COMPILE_THREADS="1",
                TORCHINDUCTOR_CACHE_DIR=str(folder / "cache"),
            )
            for key in (
                "PYTORCH_MPS_FAST_MATH",
                "PYTORCH_ENABLE_MPS_FALLBACK",
                "PYTORCH_MPS_METAL_VERSION",
            ):
                os.environ.pop(key, None)
            if test(args.child, files):
                sys.exit(10)
        return

    flags = ["--offline"] if args.offline else []
    for mode in ("stock", "reciprocal" if args.reciprocal else "known-stride"):
        code = subprocess.run(
            [sys.executable, "-I", "-B", __file__, "--child", mode, *flags], check=False
        ).returncode
        if mode == "stock" and code == 10:
            continue
        if code:
            sys.exit(f"{mode} failed (exit {code})")
        if mode == "stock" and not args.offline:
            print(
                "Stock was clean. A clean patch run cannot confirm a fix here.",
                flush=True,
            )


if __name__ == "__main__":
    main()
