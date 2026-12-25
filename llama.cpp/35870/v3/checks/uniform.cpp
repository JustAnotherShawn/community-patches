#include "ggml.h"
#include "ggml-cpu.h"
#include <vector>
#include <cmath>
#include <cstdio>
#include <cassert>
#include <cstdlib>
int main(int argc, char**argv) {
    int stride=atoi(argv[1]);
    ggml_cpu_init();
    puts("classes,rows,threads,expected,actual,abs_error,subtotal_min,subtotal_max,stock_calc,v2_calc");
    for(int nc:{128256,65536,151936}) {
        const int nr=128;
        auto *ctx=ggml_init({(8<<20)+8*size_t(nr)*nc,nullptr,false});
        assert(ctx);
        auto *x=ggml_new_tensor_2d(ctx,GGML_TYPE_F32,nc,nr);
        auto *y=ggml_new_tensor_2d(ctx,GGML_TYPE_F32,nc,nr);
        ggml_set_f32(x,0.f);ggml_set_f32(y,0.f);
        for(int i=0;i<nr;++i)ggml_set_f32_1d(y,i*nc+i,1.0f);
        auto *loss=ggml_cross_entropy_loss(ctx,x,y);
        auto *g=ggml_new_graph_custom(ctx,16,false);
        ggml_build_forward_expand(g,loss);
        double ref=std::log(double(nc));
        for(int t: {4,8,16,32,64,128}) {
             auto plan=ggml_graph_plan(g,t,nullptr);assert(plan.n_threads==t);
             std::vector<float>w((plan.work_size+3)/4,NAN);
             plan.work_data=(uint8_t*)w.data();
             assert(ggml_graph_compute(g,&plan)==GGML_STATUS_SUCCESS);
             float actual=ggml_get_f32_1d(loss,0);
             double d=0;float f=0;float lo=0,hi=-INFINITY;
             for(int j=0;j<t;++j){
                 float z=w[j*stride];assert(std::isfinite(z));
                 lo=std::min(lo,z);hi=std::max(hi,z);
                 d+=z;f+=z;
             }
             assert(lo==hi);assert(actual==(stride==1?float(d)*(-1.f/nr):-f/nr) || actual==float(d)*(-1.f/nr));
             printf("%d,%d,%d,%.17g,%.17g,%.12g,%.17g,%.17g,%.17g,%.17g\n",nc,nr,t,ref,actual,std::abs(actual-ref),lo,hi,float(d)*(-1.f/nr),-f/nr);fflush(stdout);
        }
        ggml_free(ctx);
    }
}
