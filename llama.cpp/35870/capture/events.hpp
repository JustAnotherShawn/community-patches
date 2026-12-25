// Compile only in the isolated, single-graph replay executable.
#pragma once
#include <chrono>
#include <cstdint>

struct Span {
    int64_t begin, writing, written, offset;
};
struct alignas(256) Lane {
    int64_t first, limit, scratch, arrival, release, finish;
    float sent;
    Span spans[16];
};
inline int64_t stamp() {
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}
inline int64_t offset_bytes(const void * p, const void * base) {
    return static_cast<int64_t>(reinterpret_cast<uintptr_t>(p) - reinterpret_cast<uintptr_t>(base));
}
extern Lane lanes[8];
