// ggml-org/llama.cpp #35870 – CPU cross-entropy correctness check.
// A zero logit vector gives each class probability 1/classes. For a one-hot
// label, the mean cross entropy must therefore be log(classes) in every run.
#include "ggml.h"
#include "ggml-cpu.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

int main() {
    constexpr int classes = 128256;
    constexpr int examples = 128;
    constexpr int repeats = 3;
    constexpr double tolerance = 1e-5;
    const double expected = std::log(double(classes));
    bool ok = true;

    ggml_cpu_init();
    std::printf("classes=%d examples=%d expected=%.10f tolerance=%g\n",
                classes, examples, expected, tolerance);

    for (int threads : {8, 128}) {
        ggml_context * ctx = ggml_init({384 * 1024 * 1024, nullptr, false});
        if (!ctx) return 2;
        auto * logits = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, classes, examples);
        auto * labels = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, classes, examples);
        ggml_set_f32(logits, 0.0f);
        ggml_set_f32(labels, 0.0f);
        for (int i = 0; i < examples; ++i) {
            ggml_set_f32_1d(labels, i * classes + i % classes, 1.0f);
        }

        auto * loss = ggml_cross_entropy_loss(ctx, logits, labels);
        auto * graph = ggml_new_graph_custom(ctx, 16, false);
        ggml_build_forward_expand(graph, loss);

        int failures = 0;
        double lo = INFINITY;
        double hi = -INFINITY;
        double max_error = 0.0;
        for (int i = 0; i < repeats; ++i) {
            if (ggml_graph_compute_with_ctx(ctx, graph, threads) != GGML_STATUS_SUCCESS) {
                ggml_free(ctx);
                return 2;
            }
            const double value = ggml_get_f32_1d(loss, 0);
            const double error = std::abs(value - expected);
            lo = std::min(lo, value);
            hi = std::max(hi, value);
            max_error = std::max(max_error, error);
            if (!std::isfinite(value) || error > tolerance) ++failures;
        }
        std::printf("threads=%d failures=%d/%d min=%.10f max=%.10f max_abs_error=%.10g\n",
                    threads, failures, repeats, lo, hi, max_error);
        ok = ok && failures == 0;
        ggml_free(ctx);
    }
    return ok ? 0 : 1;
}
