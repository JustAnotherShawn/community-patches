#include "ggml.h"
#include "ggml-cpu.h"
#include "events.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

Lane lanes[8];

static ggml_tensor * loss_graph(ggml_context * ctx) {
    auto * x = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, 128, 64);
    auto * y = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, 128, 64);
    ggml_set_f32(x, 0); ggml_set_f32(y, 0);
    for (int i = 0; i < 64; ++i) ggml_set_f32_1d(y, i*128+i, 1);
    return ggml_cross_entropy_loss(ctx, x, y);
}

static ggml_tensor * attention_graph(ggml_context * ctx, int rows) {
    auto * q = ggml_new_tensor_4d(ctx, GGML_TYPE_F32, 128, 16, 1, 1);
    auto * k = ggml_new_tensor_4d(ctx, GGML_TYPE_F16, 128, 8, rows, 1);
    auto * v = ggml_new_tensor_4d(ctx, GGML_TYPE_F16, 128, 8, rows, 1);
    auto * mask = ggml_new_tensor_4d(ctx, GGML_TYPE_F16, rows, 1, 1, 1);
    std::memset(mask->data, 0, ggml_nbytes(mask));
    uint32_t s = 1433;
    auto next = [&]() {
        s = 1664525U*s + 1013904223U;
        return (int(s>>8) - 8388608)*(1.f/4194304);
    };
    for (int i = 0; i < 2048; ++i) ((float *) q->data)[i] = next();
    std::vector<float> block(8192);
    for (auto * tensor : {k, v}) {
        for (int64_t b = 0; b < ggml_nelements(tensor); b += block.size()) {
            for (auto & x : block) x = next();
            ggml_fp32_to_fp16_row(block.data(), (ggml_fp16_t *) tensor->data + b, block.size());
        }
    }
    auto perm = [ctx](ggml_tensor * t) { return ggml_permute(ctx, t, 0, 2, 1, 3); };
    auto * out = ggml_flash_attn_ext(ctx, perm(q), perm(k), perm(v), mask, 1.f/std::sqrt(128.f), 0, 0);
    ggml_flash_attn_ext_set_n_kv_max(out, 0);
    ggml_prec_set_acc(out, GGML_PREC_F32);
    return out;
}

static void record(int threads, int depth) {
    auto * ctx = ggml_init({size_t(4096)*depth + (8u<<20), nullptr, false});
    GGML_ASSERT(ctx);
    auto * out = depth ? attention_graph(ctx, depth) : loss_graph(ctx);
    auto * graph = ggml_new_graph_custom(ctx, 128, false);
    ggml_build_forward_expand(graph, out);
    auto plan = ggml_graph_plan(graph, threads, nullptr);
    std::vector<uint8_t> space(plan.work_size + 128);
    plan.work_data = (uint8_t *) ((uintptr_t(space.data())+127) & ~uintptr_t(127));
    bool got_ok = false, got_error = false;
    for (int trial = 0; trial < (depth ? 11 : 512); ++trial) {
        for (auto & lane : lanes) lane = {};
        GGML_ASSERT(ggml_graph_compute(graph, &plan) == GGML_STATUS_SUCCESS);
        float value = ggml_get_f32_1d(out, 0);
        GGML_ASSERT(std::isfinite(value));
        bool error = !depth && std::abs(value - std::log(128.0)) > 1e-5;
        if (depth && trial < 2) continue;
        if (!depth && (error ? got_error : got_ok)) continue;
        (error ? got_error : got_ok) = true;
        auto origin = lanes[0].spans[0].begin;
        for (int i = 0; i < threads; ++i) origin = std::min(origin, lanes[i].spans[0].begin);
        auto ns = [origin](int64_t t) { return (long long) (t - origin); };
        std::printf("run %d %d %d %.9g\n", threads, depth, trial+1, value);
        for (int i = 0; i < threads; ++i) {
            auto & l = lanes[i];
            float retained = 0;
            // This graph contains one operation. Inspect after all workers return.
            if (!depth) std::memcpy(&retained, plan.work_data+l.spans[0].offset, sizeof(float));
            GGML_ASSERT(l.arrival && l.release && l.finish && std::isfinite(retained));
            std::printf("lane %lld %lld %lld %lld %lld %lld %.9g %.9g\n",
                (long long) l.first, (long long) l.limit, (long long) l.scratch,
                ns(l.arrival), ns(l.release), ns(l.finish), l.sent, retained);
            for (int j = 0; j < (depth ? 16 : 1); ++j) {
                auto & e = l.spans[j];
                GGML_ASSERT(e.begin <= e.writing && e.writing <= e.written && e.written <= l.arrival);
                std::printf("span %lld %lld %lld %lld\n", ns(e.begin), ns(e.writing), ns(e.written), (long long) e.offset);
            }
        }
        if (!depth && got_ok && got_error) break;
    }
    ggml_free(ctx);
}

int main() {
    ggml_cpu_init();
    for (int threads : {4, 8}) {
        for (int depth : {0, 512, 4096, 8192}) record(threads, depth);
    }
}
