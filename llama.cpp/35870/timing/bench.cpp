// Synthetic Qwen3-1.7B shape. Each process owns one CPU pool.
// Run by itself. test_align_bytes is written only between synchronous graph calls.
#include "ggml.h"
#include "ggml-cpu.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <vector>

int main(int argc, char ** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: bench stock|study 4|8 output.bin\n");
        return 2;
    }
    const char * mode = argv[1];
    const int threads = std::atoi(argv[2]);
    if (threads != 4 && threads != 8) return 2;

    auto * line = static_cast<int *>(dlsym(RTLD_DEFAULT, "test_align_bytes"));
    if (std::strcmp(mode, line ? "study" : "stock") != 0) {
        std::fprintf(stderr, "Check the loaded ggml-cpu library and benchmark mode\n");
        return 2;
    }
    FILE * dump = std::fopen(argv[3], "wb");
    if (!dump) return 3;
    ggml_cpu_init();
    auto params = ggml_threadpool_params_default(threads);
    ggml_threadpool * pool = ggml_threadpool_new(&params);
    if (!pool) return 4;

    std::puts("mode,t,active,trial,position,pad,work,n,us");
    std::vector<int> lengths = {256, 512, 4096, 8192};
    if (threads == 8) std::reverse(lengths.begin(), lengths.end());
    std::vector<float> buf(8192);
    for (int len : lengths) {
        ggml_context * ctx = ggml_init({size_t(4096)*len + 8*1024*1024, nullptr, false});
        if (!ctx) return 5;
        auto * q = ggml_new_tensor_4d(ctx, GGML_TYPE_F32, 128, 16, 1, 1);
        auto * k = ggml_new_tensor_4d(ctx, GGML_TYPE_F16, 128, 8, len, 1);
        auto * v = ggml_new_tensor_4d(ctx, GGML_TYPE_F16, 128, 8, len, 1);
        auto * mask = ggml_new_tensor_4d(ctx, GGML_TYPE_F16, len, 1, 1, 1);
        std::memset(mask->data, 0, ggml_nbytes(mask));

        // Reset the same input generator for each length and thread count.
        uint32_t s = 1433;
        auto next = [&]() {
            s = 1664525U*s + 1013904223U;
            return (int(s >> 8) - 8388608) * (1.f/4194304);
        };
        for (int i = 0; i < 128*16; i++) ((float *) q->data)[i] = next();
        for (auto * t : {k, v}) {
            for (int64_t b = 0; b < ggml_nelements(t); b += buf.size()) {
                for (float & x : buf) x = next();
                ggml_fp32_to_fp16_row(buf.data(), (ggml_fp16_t *) t->data + b, buf.size());
            }
        }
        q = ggml_permute(ctx, q, 0, 2, 1, 3);
        k = ggml_permute(ctx, k, 0, 2, 1, 3);
        v = ggml_permute(ctx, v, 0, 2, 1, 3);
        auto * result = ggml_flash_attn_ext(ctx, q, k, v, mask, 1.f/std::sqrt(128.f), 0, 0);
        ggml_flash_attn_ext_set_n_kv_max(result, 0);
        ggml_prec_set_acc(result, GGML_PREC_F32);
        auto * g = ggml_new_graph_custom(ctx, 128, false);
        ggml_build_forward_expand(g, result);

        const int order[6][3] = {
            {1,64,128}, {128,64,1}, {64,128,1}, {1,128,64}, {128,1,64}, {64,1,128},
        };
        if (line) *line = 128;
        auto maxplan = ggml_graph_plan(g, threads, pool);
        void * mem = nullptr;
        if (posix_memalign(&mem, 128, maxplan.work_size)) return 6;
        std::memset(mem, 0, maxplan.work_size);
        std::vector<float> expected(2048);
        for (int trial = 0; trial < (line ? 18 : 1); trial++) {
            for (int position = 0; position < (line ? 3 : 1); position++) {
                int padding = line ? order[trial%6][position] : 0;
                if (line) *line = padding;
                auto plan = ggml_graph_plan(g, threads, pool);
                if (plan.work_size > maxplan.work_size) return 7;
                plan.work_data = static_cast<uint8_t *>(mem);
                // 16 floats of per-worker padding in the pinned arm64/x86 CPU builds.
                const uintptr_t base = uintptr_t(mem) + threads*(128 + 2*128 + 16)*sizeof(float);
                if (base%128) return 8;
                auto run = [&] {
                    if (ggml_graph_compute(g, &plan) != GGML_STATUS_SUCCESS) std::abort();
                };
                for (int i = 0; i < 3; i++) run();
                if (trial == 0 && position == 0) {
                    std::memcpy(expected.data(), result->data, 2048*sizeof(float));
                    for (float x : expected) if (!std::isfinite(x)) return 9;
                    if (std::fwrite(expected.data(), sizeof(float), 2048, dump) != 2048) return 10;
                }
                if (std::memcmp(expected.data(), result->data, 2048*sizeof(float))) return 11;
                const int n = std::max(6, 65536/len);
                auto begin = std::chrono::steady_clock::now();
                for (int i = 0; i < n; i++) run();
                auto elapsed = std::chrono::steady_clock::now() - begin;
                const double us = std::chrono::duration<double, std::micro>(elapsed).count()/n;
                if (std::memcmp(expected.data(), result->data, 2048*sizeof(float))) return 12;
                std::printf("%s,%d,%d,%d,%d,%d,%zu,%d,%.6f\n",
                            mode, threads, len, trial, position, padding, plan.work_size, n, us);
            }
            std::fflush(stdout);
        }
        std::free(mem);
        ggml_free(ctx);
    }
    ggml_threadpool_free(pool);
    return std::fclose(dump) == 0 ? 0 : 13;
}
