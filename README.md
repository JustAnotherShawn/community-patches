# Community patches

Small experiments for open issues. Each folder links to the original report, credits the starting point and includes a way to check the result.

| Project | Issue | Experiment |
| --- | --- | --- |
| llama.cpp | [#35693](https://github.com/ggml-org/llama.cpp/issues/35693) | [Do CPU thread counts change Flash Attention results?](llama.cpp/35693/) |
| llama.cpp | [#35870](https://github.com/ggml-org/llama.cpp/issues/35870) | [Replay CPU worker activity and test cross-entropy padding](llama.cpp/35870/) · [V3 tests and 64 vs 128 byte measurements](llama.cpp/35870/v3/) |
| Godot | [#110724](https://github.com/godotengine/godot/issues/110724) | [Why a falling cube fills 2,048 Jolt job slots](godot/110724/) · [Offline replay](godot/110724/Godot-110724-Replay.html) |
| DuckDB | [#30652](https://github.com/duckdb/duckdb/issues/30652) | [Why two adjacent pages can skip a row](duckdb/30652/) · [Test results](duckdb/30652/Verification.md) |
| PyTorch | [#210684](https://github.com/pytorch/pytorch/issues/210684) | [BF16 patches and M4 Pro predictions](pytorch/210684/patches/) · [Metal check](pytorch/210684/METAL.md) · [Original CPU comparison](pytorch/210684/) |
| Warzone 2100 | [#4957](https://github.com/Warzone2100/warzone2100/issues/4957) | [Can trucks reach the oil?](warzone2100/4957/) · [Claiming and building](warzone2100/build-orders/) · [AI oil selection](warzone2100/ai-oil/) · [All patches](warzone2100/) |
| Apache DataFusion | [Window functions and frames · #28354](https://github.com/apache/datafusion/issues/28354) | [Can an expired row change an answer?](datafusion/windows/) · [History back to 2022](datafusion/windows/history/) · [Four reproductions](datafusion/windows/examples/) · [Patches and measurements](datafusion/windows/review/) |
| SciPy | [#27353](https://github.com/scipy/scipy/issues/27353) | [Can a value outside a window change its mean?](scipy/27353/) · [Quick check](scipy/27353/reproduce.py) · [Patch](scipy/27353/scipy-27353.patch) · [Results](scipy/27353/results/replay.txt) |
| Jolt Physics | [#2307](https://github.com/jrouwe/JoltPhysics/issues/2307) · [#2308](https://github.com/jrouwe/JoltPhysics/pull/2308) | [Where did 1.5 metres of overlap go?](joltphysics/2307/) · [One-test reproducer](joltphysics/2307/history/) · [Patches](joltphysics/2307/patches/) · [Stock comparison](joltphysics/2307/coverage/) · [Optional contact solver](joltphysics/2307/solver/) |
