# llama.cpp #35870 · v3 on one Apple M5

[Original discussion](https://github.com/ggml-org/llama.cpp/issues/35870) · [KonstantinUsanov’s v3 attachment](https://github.com/user-attachments/files/36842791/false-sharing-fixes-v3.patch) · [Previous experiments](https://github.com/JustAnotherShawn/community-patches/tree/01045cb3d4501f94c6ca06698b2be2e2c7a64505/llama.cpp/35870)

The v3 loss and gradient results matched stock on the tested CPU paths. Wider spacing helped continuously updated counters at high thread counts. Flash Attention showed a smaller, workload-dependent difference.

## Correctness

- Base revision b13368, commit 7b923e60af99239b876f33c192b736623ab573cf. v3 SHA-256 was 7b49dda2c15254a032198584bcbd1407ae330ef913b9898ce795915cd5573395.
- Release builds on Apple M5, native CPU, Metal, BLAS, Accelerate and OpenMP off. Uniform loss returned zero failures in 1,920 calls each at 1, 4 and 8 threads. COUNT_EQUAL passed all 288 checks for each build.
- For zero logits and one-hot labels the exact loss is ln(classes). At 128,256 classes, 128 examples and 128 software workers, v2 returned 11.7617998123, compared with 11.7617835999 in both stock and v3. Using an absolute tolerance of 1e-5, v2 failed three times out of three. Both stock and v3 passed all three. These were oversubscribed arithmetic checks on a 10-core machine.
- The original 160 nonuniform results matched stock. An extended sweep of 20 shapes at 1, 4, 8, 17 and 32 threads also matched, including the compacted worker subtotals. All 60 gradient arrays compared byte for byte. The 18 larger uniform checks matched. Flash Attention comparisons covered four sequence lengths at 4 and 8 threads. Results are compared within a thread count.
- The forward gather is safe. Once all workers publish and reach the barrier, copying slot i to index i in ascending order cannot destroy a future source. At more than 16 workers the compacted prefix can overwrite former source slots, so read the contiguous prefix afterwards.
- In this build ggml_vec_sum_f32 uses a double accumulator. The final division by 128 has an exactly representable reciprocal. The test does not establish any particular SIMD summation tree.

Run `sh checks/run.sh` on macOS with Python 3, Git, CMake, curl and a C++17 compiler to rebuild stock and v3 in a new temporary directory. Allow around 1 GB for temporary gradient output plus checkout and build space. The script only removes the two temporary gradient files on success. You may supply an absolute local Git repository path and an absolute v3 patch path as arguments. v2 files are historical controls. The script targets stock and v3. Both expose contiguous subtotals after the operation.

## Counter stress test

Each thread increments its own 32-bit atomic 300,000 times. The base is 4096-byte aligned. The offset is either 0 or 64 bytes, and stride is the byte distance between neighbouring counters. Each shuffled round contains every layout at each thread count. Two warm-up rounds are discarded. Timings span the earliest start to the latest finish, excluding thread launch and joins. The overlap column is the fraction of that interval shared by every writer. Threads are scheduled by macOS without affinity. The CPU exposes two performance levels of four and six cores. These timings cannot establish placement or a physical cache-line size. The system denied a direct hw.cachelinesize query.

| Writers | 64 B median, µs | 128 B median, µs | Median paired time saved | 128 B wins |
| ---: | ---: | ---: | ---: | ---: |
| 2 | 519.0 | 518.6 | 0.3% | 17/30 |
| 3 | 524.9 | 520.4 | 0.1% | 15/30 |
| 4 | 574.6 | 556.0 | 3.0% | 21/30 |
| 5 | 960.8 | 600.6 | 35.8% | 29/30 |
| 6 | 1073.2 | 650.1 | 39.9% | 30/30 |
| 7 | 1043.8 | 661.1 | 37.3% | 30/30 |
| 8 | 1219.2 | 678.0 | 43.2% | 30/30 |
| 9 | 1274.0 | 674.6 | 45.4% | 30/30 |
| 10 | 1367.8 | 724.3 | 48.6% | 30/30 |

This table uses `sweep-teams.csv`, offset zero, and median of 100 × (1 − time128 / time64) per pair. The first sweep in `multi.csv` also showed a large eight-writer effect (49.0% lower time, 30/30 wins) but a more variable four-writer result (25.4% lower). The two scripts also report throughput change, a different measure from time saved.

```sh
cd counters
c++ -O3 -std=c++17 -mcpu=native -pthread sweep-teams.cpp -o sweep-teams
./sweep-teams > new.csv
python3 teams.py new.csv
```

Use `multi.cpp` and `multi.py` for the first sweep. Adjust the native compiler flag if building on another architecture.

## Split-KV Flash Attention

The two independent sessions used the same layout study binary based on b13368 with a selectable partial stride. This isolates the stride choice from the other v3 changes. At head width 128, each partial occupies 520 bytes. In the 16-head, 8-worker case, 576-byte spacing puts 64 of 127 neighbouring boundaries on a shared 128-byte block when the base is 128-byte aligned. A 640-byte stride eliminates those shared boundaries. This describes possible sharing. The calculation does not measure coherence traffic.

Across both sessions, going from 576 to 640 bytes at eight threads gave paired median throughput changes of +1.29% at 512 KV rows, −0.54% at 4,096 and −0.98% at 8,192. At four threads the corresponding results were +0.65%, +0.06% and +0.20%. All middle 50% intervals included zero. There were 36 pairs per setting. The 256-row control skips split-KV. No end-to-end model throughput claim follows from these measurements.

Run `cd attention` from the folder containing this README, then `python3 compare.py session-1 session-2` for a direct 64 versus 128 comparison. The calculation is 100 × (time64 / time128 − 1). Run `sh run.sh` for a fresh macOS or Linux study using the original harness. Its summary compares each setting to packed. To compare 64 against 128 directly, run `python3 compare.py PATH_TO_RESULTS`. The instrumented stride switch is for this single-process test only.

For follow-up work, test barrier counters separately. The compiled v3 pool places n_barrier and n_barrier_passed at offsets 256 and 320. current_chunk and stop remain four bytes apart at 384 and 388. Worker indexing advances by 544 bytes despite a 576-byte allocation budget per worker. Changing allocation size alone leaves the C array stride unchanged.
