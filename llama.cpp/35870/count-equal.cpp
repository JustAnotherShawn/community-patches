// CPU COUNT_EQUAL correctness check for ggml-org/llama.cpp issue 35870.
// Compare all-equal, all-different and mixed rows with a scalar count.
#include "ggml.h"
#include "ggml-cpu.h"
#include <cstdint>
#include <cstdio>
#include <cstring>

int main() {
    constexpr int shapes[][2] = {{1, 1}, {31, 3}, {128, 64}, {257, 97}};
    constexpr int thread_counts[] = {1, 4, 8};
    constexpr int repeats = 8;
    bool success = true;
    ggml_cpu_init();
    for (int threads : thread_counts) {
        int tests = 0;
        int failures = 0;
        for (const auto & shape : shapes) {
            ggml_context * ctx = ggml_init({4 * 1024 * 1024, nullptr, false});
            if (!ctx) return 2;
            auto * a = ggml_new_tensor_2d(ctx, GGML_TYPE_I32, shape[0], shape[1]);
            auto * b = ggml_new_tensor_2d(ctx, GGML_TYPE_I32, shape[0], shape[1]);
            auto * count = ggml_count_equal(ctx, a, b);
            if (count->type != GGML_TYPE_I64) return 2;
            auto * graph = ggml_new_graph_custom(ctx, 16, false);
            ggml_build_forward_expand(graph, count);
            for (int pattern = 0; pattern < 3; ++pattern) {
                int64_t expected = 0;
                for (int i = 0; i < shape[0]*shape[1]; ++i) {
                    const int x = (17*i + 31) % 257 - 128;
                    const int y = x + (pattern == 2 ? (i % 5 != 0) : pattern);
                    ggml_set_i32_1d(a, i, x);
                    ggml_set_i32_1d(b, i, y);
                    expected += (x == y);
                }
                for (int r = 0; r < repeats; ++r) {
                    if (ggml_graph_compute_with_ctx(ctx, graph, threads) != GGML_STATUS_SUCCESS) return 2;
                    int64_t got;
                    std::memcpy(&got, count->data, sizeof(got));
                    ++tests;
                    if (expected != got) ++failures;
                }
            }
            ggml_free(ctx);
        }
        std::printf("threads=%d failures=%d/%d\n", threads, failures, tests);
        success = success && failures == 0;
    }
    return success ? 0 : 1;
}
