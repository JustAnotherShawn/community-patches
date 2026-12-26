"""Private diagnostic build only. Apply once to a clean or adapted 4.7.2 tree."""
import sys
from pathlib import Path
root = Path(sys.argv[1]) / 'modules/jolt_physics/spaces'
cpp, header = [root/('jolt_job_system.' + ext) for ext in ('cpp', 'h')]
body, h = cpp.read_text(),header.read_text()
def put(s, a, b):
    assert s.count(a)==1, a
    return s.replace(a,b)

h=put(h,'\t\tJob(const char *p_name','\t\tuint32_t probe_slot = 0;\n\t\tJob(const char *p_name')
insertion = r'''
#include "core/os/mutex.h"
#include <cstdio>
namespace {
struct JobCensus {
    BinaryMutex guard;
    void *slots[JPH::cMaxPhysicsJobs] = {};
    unsigned born[JPH::cMaxPhysicsJobs] = {};
    unsigned step = 0, created = 0, reclaimed = 0;
    std::atomic<unsigned> worker_calls{0};
    bool reported = false;
    void add(unsigned slot, void *job) {
        MutexLock lock(guard);
        slots[slot] = job;
        born[slot] = step;
        ++created;
    }
    void remove(unsigned slot) {
        MutexLock lock(guard);
        slots[slot] = nullptr;
        ++reclaimed;
    }
    template<class T>
    void record(const char *phase, bool full = false, const char *name = "-") {
        MutexLock lock(guard);
        if (full && reported) return;
        if (full) reported = true;
        if (!full && step > 160 && step % 200 != 0) return;
        char states[JPH::cMaxPhysicsJobs + 1] = {};
        unsigned occupied = 0, done = 0, older = 0;
        for (unsigned i=0; i<JPH::cMaxPhysicsJobs; ++i) {
            T *job = static_cast<T *>(slots[i]);
            states[i] = '.';
            if (!job) continue;
            ++occupied;
            const bool completed = job->IsDone();
            const bool prior = born[i] < step;
            done += completed;
            older += prior && completed;
            states[i] = completed ? (prior ? 'o' : 'd') : 'p';
        }
        std::fprintf(stderr, "SLOTS,%u,%s,%u,%u,%u,%u,%u,%u,%s,%s\n", step,phase,created,reclaimed,occupied,done,older,worker_calls.load(),states,name?name:"?");
    }
};
JobCensus census;
}
'''
token='#include <Jolt/Physics/PhysicsSettings.h>'
body=put(body,token,token+'\n'+insertion)
for sig in ('void JoltJobSystem::Job::_execute(void *p_user_data) {','void JoltJobSystem::Job::execute() {'):
    if sig in body:
        body=put(body,sig,sig+'\n\tcensus.worker_calls.fetch_add(1, std::memory_order_relaxed);')
body=put(body,'job = &jobs.Get(job_index);','job = &jobs.Get(job_index);\n\t\t\tjob->probe_slot = job_index;\n\t\t\tcensus.add(job_index, job);')
body=put(body,'WARN_PRINT_ONCE("Jolt Physics job system','census.record<Job>("full", true, p_name);\n\t\tWARN_PRINT_ONCE("Jolt Physics job system')
body=put(body,'jobs.DestructObject(job);','census.remove(job->probe_slot);\n\t\tjobs.DestructObject(job);')
body=put(body,'void JoltJobSystem::pre_step() {','void JoltJobSystem::pre_step() {\n\tMutexLock lock(census.guard);\n\t++census.step;')
pre,b=body.split('void JoltJobSystem::post_step() {')
mid,post=b.split('\n}',1)
body=pre+'void JoltJobSystem::post_step() {\n\tcensus.record<Job>("before");'+mid+'\n\tcensus.record<Job>("after");\n}'+post
header.write_text(h)
cpp.write_text(body)
