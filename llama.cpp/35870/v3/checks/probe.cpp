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


#include <cassert>
#include <cstdlib>
int main(int argc, char **argv) {
    assert(argc == 2);
    const int stride = std::atoi(argv[1]);
    ggml_cpu_init();
    const int shapes[][2]={{32,21},{128,64},{257,71},{1024,33},{4096,9},
        {128,129},{4096,129},{32768,129},{65536,129},{128256,129},{151936,129},
        {1024,128},{1024,511},{1024,512},{1024,2049},{1024,8192},{1024,16385},
        {32768,512},{128256,64},{151936,64}};
    std::puts("classes,rows,threads,ref,observed,stock,float_mul,double_div,v2,parts");
    for(const auto &shape: shapes) {
        const int nc=shape[0], nr=shape[1];
        const size_t n=size_t(nr)*nc;
        ggml_context *ctx=ggml_init({(8<<20)+12*n,nullptr,false});
        assert(ctx);
        auto *x=ggml_new_tensor_2d(ctx,GGML_TYPE_F32,nc,nr);
        auto *y=ggml_new_tensor_2d(ctx,GGML_TYPE_F32,nc,nr);
        const double ref=fill_case(x,y,nc,nr);
        auto *loss=ggml_cross_entropy_loss(ctx,x,y);
        auto *g=ggml_new_graph_custom(ctx,16,false);
        ggml_build_forward_expand(g,loss);
        auto *up=ggml_new_tensor_1d(ctx,GGML_TYPE_F32,1);
        ggml_set_f32(up,1.0f);
        auto *grad=ggml_cross_entropy_loss_back(ctx,up,x,y);
        auto *back=ggml_new_graph_custom(ctx,16,false);
        ggml_build_forward_expand(back,grad);
        for(int t: {1,4,8,17,32}) {
            auto plan=ggml_graph_plan(g,t,nullptr);
            assert(plan.n_threads==t);
            std::vector<float> w((plan.work_size+3)/4,NAN);
            plan.work_data=(uint8_t*)w.data();
            assert(ggml_graph_compute(g,&plan)==GGML_STATUS_SUCCESS);
            float actual=ggml_get_f32_1d(loss,0);
            double d=0;
            float f=0;
            for(int j=0;j<t;++j) {
                float v=w[j*stride];
                assert(std::isfinite(v));
                d+=double(v); f+=v;
            }
            const float mul=-1.f/float(nr),stock=float(d)*mul,v2=-f/float(nr);
            assert(actual==(stride==1 ? stock : v2) || (stride>1 && actual==stock));
            std::printf("%d,%d,%d,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,",nc,nr,t,ref,actual,stock,f*mul,-float(d)/float(nr),v2);
            for(int j=0;j<t;++j) std::printf("%a ",w[j*stride]);
            std::puts("");
            std::fflush(stdout);
            if(n < 1200000 || t==8) {
                auto bp=ggml_graph_plan(back,t,nullptr);
                std::vector<uint8_t> tmp(bp.work_size);
                bp.work_data=tmp.data();
                assert(ggml_graph_compute(back,&bp)==GGML_STATUS_SUCCESS);
                assert(std::fwrite(grad->data,sizeof(float),n,stderr)==n);
            }
        }
        ggml_free(ctx);
    }
    return 0;
}
