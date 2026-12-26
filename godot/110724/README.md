# Godot #110724 | Why one cube can fill 2,048 Jolt job slots

**[View the offline replay](Godot-110724-Replay.html)** · [One-cube test](test/) · [Timing data](results/timings.csv) · [State comparisons](results/states.csv)

Download the replay with GitHub’s **Download raw file** button, then open the HTML locally. Select a worker count, press **Replay** and use **First stall** to inspect the allocation that blocked. The grids use recorded job slots. No engine or network connection is needed.

In Godot 4.7.2 on macOS arm64, holding both workers for 150 ms triggered a warning in 8/8 stock runs and 0/8 with FlippABird’s proposed fix. Six separate pairs of physics recordings matched byte for byte. The artificial hold makes this a stress test.

## Credit and scope

 The original [issue](https://github.com/godotengine/godot/issues/110724) is by Temptica. Thanks to [psovik](https://github.com/godotengine/godot/issues/110724#issuecomment-6238999150) for the Linux reproducer and controls, [mihe](https://github.com/godotengine/godot/issues/110724#issuecomment-6266670843) for the single-body observation, and [FlippABird](https://github.com/godotengine/godot/issues/110724#issuecomment-7039091925) for the diagnosis and proposed fix. The original diff targets master. The only adaptation to the posted diff substitutes the 4.7.2 literal "Jolt Physics" for PhysicsServer3DManager::JOLT_PHYSICS_NAME.

## Why step 103

[Godot queues a task holding an extra job reference](https://github.com/godotengine/godot/blob/4.7.2-stable/modules/jolt_physics/spaces/jolt_job_system.cpp#L98-L106). [Jolt's barrier](https://github.com/godotengine/godot/blob/4.7.2-stable/thirdparty/jolt_physics/Jolt/Core/JobSystemWithBarrier.cpp#L110-L147) can run the job on the waiting thread. The pending worker task still owns its reference. With every worker temporarily occupied, 102 completed steps × 20 jobs used 2,040 slots. At step 103 the next eight allocations filled the pool. FinalizeIslands was the ninth allocation. Immediately before that allocation could proceed, 2,040 of the 2,048 slots reported IsDone(), with zero worker executions of the queued tasks. The eight unfinished jobs were all from the current step. The warning is emitted once per process, so the trial count is the number of runs that warned.

The patch lets worker tasks pull jobs from a separate queue. The end of each step can release completed jobs even when the runners have yet to execute. In the paired trace the 20 occupied slots before cleanup dropped to zero after cleanup on every one of the first 160 steps.

## Fixed-rate stress results

All pool workers were deliberately held for 150 ms using independent timed waits. The headless simulation ran with a fixed 60 FPS and 480 physics ticks per simulated second. The longest interval includes everything between consecutive physics callbacks. Values below are medians of the per-run maxima. Build order alternated. No slot tracing or state capture ran in these timing trials.

| Workers | Cubes | Early jobs per step | First full step | Runs with warning, stock → patch | Median longest interval, stock → patch |
|---:|---:|---:|---:|---:|---:|
| 1 | 1 | 17 | 121 | 4/4 → 0/4 | 147.83 → 1.91 ms |
| 2 | 1 | 20 | 103 | 8/8 → 0/8 | 147.90 → 2.08 ms |
| 4 | 1 | 24 | 86 | 4/4 → 0/4 | 148.23 → 1.85 ms |
| 2 | 64 | 20 | 103 | 4/4 → 0/4 | 146.55 → 1.91 ms |

In each trace the first full step matched floor(2048 / jobs per step) + 1. This assumes constant job production with no reclaim. With zero or one of two workers occupied, neither build warned in the eight runs per configuration in this series. Less controlled scheduling can produce intermittent warnings.

**State verification.** Six additional paired runs each compared 2,399 snapshots including the complete transform, linear and angular velocities and sleep flag of every cube as 19 float32 values. All 24,066,768 compared bytes agreed. See results/states.csv for the counts. Run the comparison again to regenerate the snapshots in a temporary directory. These are sampled public states, not all internal solver state.

**Paced controls.** With a 120 FPS cap and no fixed FPS, 350 ms of contention at 480 Hz reproduced the warning in 3/3 stock and 0/3 patched runs. The shorter frequency sweep is in paced.csv. At 60 Hz, a 2.2-second hold with sleeping allowed left just 1,460 jobs created by step 120. Disabling sleep in the same scene brought the stock stall back at step 103 and left the patched build clean. See awake.csv for that single pair plus its traced counterpart. This test cannot establish how often normal games encounter a sufficiently long backlog.

**Unblocked load.** A separate 256-cube stack with sleeping disabled, four workers and no holds ran 500 measured steps after 100 warm-up callbacks. Neither build warned. The stock and patch medians were 246.86 and 254.79 ms in the first eight pairs and 238.51 and 221.78 ms in another eight. The direction reversed between runs. No general throughput advantage or penalty is established. This was a timing control only.

## Run

Use the original or patched Godot 4.7.2 binary. The simple reproduction needs no rebuild.

```sh
godot --headless --path test --fixed-fps 60 --quit-after 300 -- 2 150 1 -
python3 check.py
```

The four arguments after the separator are workers to occupy, duration in ms, cube count and optional state output path. A dash disables recording. The included project uses two workers. The Python driver varies the pool size in a temporary project. The offline checker validates the supplied traces and comparison summaries.

For matching custom builds, start in a fresh directory containing this kit with Xcode, SCons 4.11.1, Python 3 and curl available on macOS arm64. Run `python3 prepare.py` and review the resulting diff before building. The build downloads a pinned Godot archive and creates a dedicated source directory and four separate executables. The preparation script retrieves the diff from the original GitHub comment and verifies the adapted content. If the API is unavailable, save the original diff code block as a local text file and pass its path to `python3 prepare.py`. The verified patch stays local.

```sh
bash rebuild.sh
python3 run.py bins/stock bins/patched --traces bins/trace-stock bins/trace-patched --out new-results
python3 paced.py bins/stock bins/patched new-results/paced.csv
python3 awake.py bins/stock bins/patched bins/trace-stock bins/trace-patched new-results/awake.csv
python3 contact.py bins/stock bins/patched new-results/contact.csv
```

The custom builds use template_debug with optimize=debug and reduced modules for headless testing. The initial failure was also observed on the official 4.7.2 Mac binary. This experiment uses timed worker occupancy instead of Linux CPU affinity. No GPU pipeline compilation, full editor, long-running teardown stress or cross-platform determinism tests were performed.

## Reading each trace

Each JSON record contains the one-based step, phase, cumulative created and reclaimed counts, occupied count, completed count, completed in prior steps, worker calls, run-length encoded slots and failed job name if present. Slot codes are a dot for free, o for prior completion, d for completion this step and p for unfinished. Sampling occurs before and after cleanup, plus the first failed allocation. Worker calls count entries into the worker-side execution path, including calls to already finished jobs. Instrumentation is for this single-space experiment only. Trace runs used a 250 ms hold and separate binaries. The interactive replay shows the first 160 steps. The first-stall view pairs the failed stock allocation with the same patched step after cleanup. Select before or after cleanup for aligned snapshots.

*Assisted by OpenAI Codex with the test harness, builds, measurements, replay and analysis.*
