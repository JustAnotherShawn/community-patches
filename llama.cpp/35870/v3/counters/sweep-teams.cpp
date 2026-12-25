// C++17, no CPU pinning. 64, 128 or 256 B between 32-bit counters.
// Compare an aligned and shifted start. Each team runs once per configuration
// in each round, in shuffled order. Timings exclude thread launches and joins.
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <thread>

using Clock = std::chrono::steady_clock;
using Word = std::atomic<unsigned>;
static_assert(sizeof(Word)==4 && Word::is_always_lock_free);
alignas(4096) Word counters[1024]{};
alignas(128) Word ready{0};
alignas(128) Word go{0};
struct alignas(128) Stamp { Clock::time_point start,stop; };
Stamp stamps[10];
constexpr unsigned repeats=300000;
struct Group {unsigned workers,offset,stride;};
void writer(unsigned id, Group g) {
    auto &x=counters[(g.offset+id*g.stride)/4];
    ready.fetch_add(1);
    while(!go.load(std::memory_order_acquire)) std::this_thread::yield();
    stamps[id].start=Clock::now();
    for(unsigned j=0;j<repeats;++j) x.fetch_add(1,std::memory_order_relaxed);
    stamps[id].stop=Clock::now();
}
int main() {
    std::mt19937 rng(35871);
    std::array<Group,36> order{};
    int n=0;
    for (unsigned w : {2,3,4,5,6,7,8,9,10})
        for (auto pair : {Group{w,0,256}, Group{w,0,64}, Group{w,64,64}, Group{w,0,128}})
            order[n++]=pair;
    std::puts("round,workers,offset,stride,elapsed_ns,overlap");
    for (int round=-2;round<30;++round) {
        std::shuffle(order.begin(),order.end(),rng);
        for (auto g:order) {
            std::thread pool[10];
            ready=0;
            go=0;
            for(unsigned i=0;i<g.workers;i++) {
                counters[(g.offset+i*g.stride)/4]=0;
                pool[i]=std::thread(writer,i,g);
            }
            while(ready!=g.workers) std::this_thread::yield();
            go.store(1,std::memory_order_release);
            for(unsigned i=0;i<g.workers;i++) pool[i].join();
            auto first=stamps[0].start, last=stamps[0].stop;
            auto begin=first, end=last;
            for(unsigned i=0;i<g.workers;i++) {
                if(counters[(g.offset+i*g.stride)/4]!=repeats) return 1;
                first=std::min(first,stamps[i].start);
                last=std::max(last,stamps[i].stop);
                begin=std::max(begin,stamps[i].start);
                end=std::min(end,stamps[i].stop);
            }
            if (round>=0) std::printf("%d,%u,%u,%u,%lld,%.4f\n",round,g.workers,g.offset,g.stride,
                (long long)std::chrono::duration_cast<std::chrono::nanoseconds>(last-first).count(),
                double((end-begin).count())/(last-first).count());
        }
    }
}
