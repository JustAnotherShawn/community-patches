// Stand-alone Metal host for local timing of synthetic attention inputs.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <cstdint>
#include <cstring>
#include <cstdio>
static id<MTLDevice> dev;
static id<MTLCommandQueue> queue;
static id<MTLComputePipelineState> pipelines[5];
static id<MTLBuffer> buf[9];
static int num, heads, n, qWidth, vWidth;
static size_t bytes;
static int makebuf(int idx,const void *ptr,size_t len) {
    buf[idx]=[dev newBufferWithBytes:ptr length:len options:MTLResourceStorageModeShared];
    return buf[idx]!=nil;
}
extern "C" int prepare(int idx,const char* src) {
    @autoreleasepool {
        if(idx<0||idx>=5)return 1;
        if(!dev)dev=MTLCreateSystemDefaultDevice();
        if(!dev)return 2;
        if(!queue)queue=[dev newCommandQueue];
        if(!queue)return 3;
        NSError *error=nil;
        MTLCompileOptions *opt=[MTLCompileOptions new];
        opt.languageVersion=MTLLanguageVersion4_0;
        opt.mathMode=MTLMathModeSafe;
        opt.mathFloatingPointFunctions=MTLMathFloatingPointFunctionsPrecise;
        auto lib=[dev newLibraryWithSource:[NSString stringWithUTF8String:src] options:opt error:&error];
        if(!lib)return 4;
        auto fn=[lib newFunctionWithName:@"flex_attn_fwd"];
        if(!fn)return 5;
        auto pipe=[dev newComputePipelineStateWithFunction:fn error:&error];
        if(!pipe||pipe.threadExecutionWidth!=32||pipe.maxTotalThreadsPerThreadgroup<32)return 6;
        pipelines[idx]=pipe;
        return 0;
    }
}
extern "C" int setup(int h,int l,int q,int d,int causal,const int64_t* par,const int32_t* blocks,
    const uint16_t *Q,const uint16_t *K,const uint16_t *V) {
    @autoreleasepool {
        if (!dev || h<1||h>8||l<1||l>1024||(q!=80&&q!=96)||(d!=80&&d!=88&&d!=96))return 10;
        for(auto &b:buf)b=nil;
        heads=h;n=l;qWidth=q;vWidth=d;num=causal?9:7;
        if(par[21]!=1 && par[21]!=2)return 14;
        bytes=2*n*heads*vWidth*par[21];
        buf[0]=[dev newBufferWithLength:bytes options:MTLResourceStorageModeShared];
        if(!buf[0]||!makebuf(1,Q,2*n*heads*qWidth)||!makebuf(2,K,2*n*heads*qWidth)||!makebuf(3,V,2*n*heads*vWidth))return 11;
        int nb=causal?(l+127)/128:1;
        for(int i=4;i<num-1;i++){
            int words=i%2?nb*nb:nb;
            if(!makebuf(i,blocks,words*sizeof(int32_t)))return 12;
            blocks+=words;
        }
        if(!makebuf(num-1,par,(causal?41:34)*sizeof(int64_t)))return 13;
        return 0;
    }
}
extern "C" int bench(int idx,int repeats,uint16_t* result,double *timing) {
    @autoreleasepool {
        if(idx<0||idx>=5||!pipelines[idx]||num==0||repeats<1||repeats>64)return 20;
        memset(buf[0].contents,0xff,bytes);
        auto cb=[queue commandBuffer];
        auto enc=[cb computeCommandEncoder];
        if(!enc)return 21;
        [enc setComputePipelineState:pipelines[idx]];
        for(int i=0;i<num;i++) [enc setBuffer:buf[i] offset:0 atIndex:i];
        for(int j=0;j<repeats;j++)
            [enc dispatchThreadgroups:MTLSizeMake((n+31)/32,heads,1) threadsPerThreadgroup:MTLSizeMake(32,1,1)];
        [enc endEncoding];[cb commit];[cb waitUntilCompleted];
        if(cb.status!=MTLCommandBufferStatusCompleted)return 22;
        *timing=(cb.GPUEndTime-cb.GPUStartTime)*1e6/repeats;
        memcpy(result,buf[0].contents,bytes);
        return 0;
    }
}
