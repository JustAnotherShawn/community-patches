"""Rebuild the 25 shaders in this folder from the pinned local wheel.
Only two verified template functions are evaluated. Nothing is installed or edited in PyTorch.
"""

import ast
import hashlib
import json
import re
from importlib.util import find_spec
from pathlib import Path
from types import SimpleNamespace as Struct

base = Path(__file__).resolve().parent


def sha(s):
    return hashlib.sha256(s.encode()).hexdigest()


# Execute only the two template functions. Stub the FX translation with the
# exact text in the previously captured shapes. The original must match first.
def get(src, mask):
    module = ast.parse(src)
    module.body = [
        n
        for n in module.body
        if isinstance(n, ast.FunctionDef)
        and n.name in ("_generate_mma_shader", "_generate_metal_shader")
    ]

    def subgraph(output_var, **kwargs):
        return (
            "score_val = score_val;"
            if output_var == "score_val"
            else (
                "bool _mm0 = m_idx >= n_idx;\nmask_result = _mm0;"
                if mask
                else "float _mm0 = true;\nmask_result = _mm0;"
            )
        )

    ns = {
        "_compile_subgraph_to_metal": subgraph,
        "OrderedSet": set,
        "torch": Struct(float32="float"),
        "METAL_DTYPE_MAP": {x: x for x in ["bfloat", "float", "half"]},
        "RCP_LN2": "1.44269504088896340736f",
    }
    # Only the two functions from the hash-checked template are evaluated.
    exec(  # noqa: S102
        compile(
            module,
            "template",
            "exec",
            flags=__import__("__future__").annotations.compiler_flag,
        ),
        ns,
    )
    return ns["_generate_metal_shader"]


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


def change(a, kind):
    text = a[a.rindex("        for (int d = 0; d < D_V; d++)") : a.rindex("    }\n}")]
    assert "stride_ok" in text
    direct = text.replace("(long)d * stride_ok", "(long)d")
    if kind == "unit":
        return a.replace(text, direct)
    if kind == "branch":
        return a.replace(
            text,
            "        if (stride_ok == 1) {\n"
            + direct
            + "        } else {\n#pragma clang loop unroll_count(8)\n"
            + text
            + "        }\n",
        )


if not __debug__:
    raise SystemExit("Run without -O")
root = Path(find_spec("torch").origin).parent
template = (root / "_inductor/codegen/metal_flex_attention_template.py").read_text()
if sha(template) != "319cade4f004d4f6879ce7e00b3cc16e9be6789a7ca47f0133c4420ca577c867":
    raise SystemExit("Expected unmodified PyTorch 2.17.0.dev20261221 at 3b56baf")
embed = expander(root)
hashes = {
    (base / p): d
    for d, p in [
        line.split()
        for line in (base / "larger/sources.sha256").read_text().splitlines()
    ]
}
manifest = json.loads((base / "inputs.json").read_text())
sources = {}
for q, d, m in [
    (80, 80, True),
    (96, 96, False),
    (96, 80, True),
    (96, 88, True),
    (96, 96, True),
]:
    key = f"q{q}v{d}" + ("c" if m else "p")
    fn = get(template, m)
    raw = "\n" + fn("bfloat", q, d, None, None, m, 32, 1 / (q**0.5)) + "\n"
    assert sha(raw) == manifest[key + "_original"]["inductor"]
    a = embed(raw)
    r = a.replace(
        "long out_base =",
        "const float inv_row_sum = 1.0f / row_sum;\n        long out_base =",
    ).replace("o_acc[d] / row_sum", "o_acc[d] * inv_row_sum")
    j = a.rindex("for (int d = 0; d < D_V; d++)")
    c = a[:j] + "\n#pragma clang loop unroll_count(8)\n        " + a[j:]
    for v, text in {
        "original": a,
        "reciprocal": r,
        "original_limit8": c,
        "unit": change(a, "unit"),
        "branch": change(a, "branch"),
    }.items():
        path = base / "src" / (key + "_" + v + ".metal")
        assert sha(text) == hashes[path], path.name
        sources[path] = text
for path, text in sources.items():
    if path.exists() and path.read_text() != text:
        raise SystemExit(f"Would overwrite {path.name}")
for path, text in sources.items():
    path.parent.mkdir(exist_ok=True)
    if not path.exists():
        path.write_text(text)
print("Reconstructed and verified", len(sources), "sources")
