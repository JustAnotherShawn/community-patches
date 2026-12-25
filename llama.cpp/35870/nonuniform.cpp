// Compare output CSVs from stock and corrected builds with matching thread counts.
// Every row has deterministic logits and two nonzero target probabilities.
#include "ggml.h"
#include "ggml-cpu.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static double fill_case(ggml_tensor * logits, ggml_tensor * labels, int classes, int examples) {
    std::vector<float> row(classes);
    double total = 0.0;
    ggml_set_f32(labels, 0.0f);
    for (int r = 0; r < examples; ++r) {
        for (int c = 0; c < classes; ++c) {
            row[c] = float((37*c + 13*r + 3*c*r) % 263 - 131) / 32.0f;
            ggml_set_f32_1d(logits, r*classes + c, row[c]);
        }
        const int a = (7*r + 3) % classes;
        const int b = (a + classes/2) % classes;
        ggml_set_f32_1d(labels, r*classes + a, 0.75f);
        ggml_set_f32_1d(labels, r*classes + b, 0.25f);

        const double peak = *std::max_element(row.begin(), row.end());
        double sum = 0.0;
        for (float x : row) sum += std::exp(x - peak);
        total += peak + std::log(sum) - 0.75*row[a] - 0.25*row[b];
    }
    return total / examples;
}

int main() {
    constexpr int repeats = 8;
    constexpr double tolerance = 1e-5;
    const int shapes[][2] = {{32, 21}, {128, 64}, {257, 71}, {1024, 33}, {4096, 9}};
    ggml_cpu_init();
    bool ok = true;
    std::puts("classes,examples,threads,repeat,expected,loss,abs_error");
    for (const auto & shape : shapes) {
        const int nc = shape[0], nr = shape[1];
        for (int threads : {1, 4, 8, 17}) {
            ggml_context * ctx = ggml_init({8*1024*1024, nullptr, false});
            if (!ctx) return 2;
            auto * logits = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, nc, nr);
            auto * labels = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, nc, nr);
            const double expected = fill_case(logits, labels, nc, nr);
            auto * loss = ggml_cross_entropy_loss(ctx, logits, labels);
            auto * graph = ggml_new_graph_custom(ctx, 16, false);
            ggml_build_forward_expand(graph, loss);
            float first = 0;
            for (int r = 1; r <= repeats; ++r) {
                if (ggml_graph_compute_with_ctx(ctx, graph, threads) != GGML_STATUS_SUCCESS) {
                    ggml_free(ctx);
                    return 2;
                }
                const float value = ggml_get_f32_1d(loss, 0);
                const double error = std::abs(double(value) - expected);
                if (r == 1) first = value;
                if (!std::isfinite(value) || error > tolerance || std::memcmp(&first, &value, sizeof(value))) {
                    ok = false;
                }
                // Nine significant digits round-trip a finite float32.
                std::printf("%d,%d,%d,%d,%.15g,%.9g,%.10g\n", nc, nr, threads, r, expected, value, error);
            }
            ggml_free(ctx);
        }
    }
    return ok ? 0 : 1;
}
