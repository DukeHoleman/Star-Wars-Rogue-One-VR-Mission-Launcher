// SPDX-License-Identifier: GPL-2.0-or-later
// Opt-in, bounded, top-level PM4 counter matching the HTL-Lite 1.1 packet taxonomy.
#pragma once
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace HtlPm4 {
using Clock = std::chrono::steady_clock;
using U64 = std::uint64_t;
inline bool Enabled() {
    static const bool enabled = [] { const char* p = std::getenv("SHADPS4_PM4_CSV"); return p && *p; }();
    return enabled;
}
struct Stats {
    std::mutex mutex;
    std::array<U64, 256> submitted{};
    std::array<std::atomic<U64>, 256> executed{}, samples{}, sample_ns{};
    std::atomic<U64> wait_samples{}, wait_ns{};
    std::atomic<U64> gpu_cpu_user_100ns{}, gpu_cpu_kernel_100ns{};
    std::atomic<U64> pipeline_lookups{}, pipeline_hits{};
    std::atomic<U64> pipeline_binds{}, pipeline_binds_skipped{};
    U64 submissions{}, flips{}, dcbs{}, ccbs{}, words{}, malformed{}, skipped{}, scan_ns{};
    Clock::time_point start = Clock::now(), last = start;
    FILE* file{};
    bool attempted{};
};
inline Stats& Get() { static Stats stats; return stats; }
inline void Executed(unsigned op) {
    if (!Enabled()) return;
    Get().executed[op].fetch_add(1, std::memory_order_relaxed);
#ifdef _WIN32
    static thread_local unsigned ticks{};
    static thread_local U64 last_user{}, last_kernel{};
    if ((++ticks & 65535u) == 0) {
        FILETIME created{}, exited{}, kernel{}, user{};
        if (GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel, &user)) {
            const U64 u = (U64(user.dwHighDateTime) << 32) | user.dwLowDateTime;
            const U64 k = (U64(kernel.dwHighDateTime) << 32) | kernel.dwLowDateTime;
            if (last_user || last_kernel) {
                Get().gpu_cpu_user_100ns.fetch_add(u - last_user, std::memory_order_relaxed);
                Get().gpu_cpu_kernel_100ns.fetch_add(k - last_kernel, std::memory_order_relaxed);
            }
            last_user = u; last_kernel = k;
        }
    }
#endif
}
inline void PipelineLookup(bool hit) {
    if (!Enabled()) return;
    Get().pipeline_lookups.fetch_add(1, std::memory_order_relaxed);
    if (hit) Get().pipeline_hits.fetch_add(1, std::memory_order_relaxed);
}
inline void PipelineBind(bool skipped) {
    if (!Enabled()) return;
    Get().pipeline_binds.fetch_add(1, std::memory_order_relaxed);
    if (skipped) Get().pipeline_binds_skipped.fetch_add(1, std::memory_order_relaxed);
}
class Sample {
    unsigned op;
    bool sampled;
    Clock::time_point start;
public:
    explicit Sample(unsigned opcode, bool every_call = false) : op(opcode), sampled(false) {
        if (!Enabled()) return;
        static thread_local std::array<unsigned, 257> ticks{};
        sampled = every_call || ((++ticks[op] & 255u) == 0);
        if (sampled) start = Clock::now();
    }
    ~Sample() {
        if (!sampled) return;
        U64 ns = static_cast<U64>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count());
        if (op == 256) {
            Get().wait_samples.fetch_add(1, std::memory_order_relaxed);
            Get().wait_ns.fetch_add(ns, std::memory_order_relaxed);
        } else {
            Get().samples[op].fetch_add(1, std::memory_order_relaxed);
            Get().sample_ns[op].fetch_add(ns, std::memory_order_relaxed);
        }
    }
};
struct Local {
    std::array<U64,256> op{};
    U64 dcb{}, ccb{}, words{}, malformed{}, skipped{};
    unsigned blocks{};
};
inline void Scan(Local& s, const std::uint32_t* p, unsigned n) {
    if (!n) return;
    if (!p || (reinterpret_cast<std::uintptr_t>(p) & 3) || ++s.blocks > 512 || n > 2097152 - s.words) {
        ++s.skipped; return;
    }
    s.words += n;
    while (n) {
        const auto h = *p; const unsigned type = h >> 30, op = (h >> 8) & 255;
        if (type == 2) { ++p; --n; continue; }
        const unsigned size = ((h >> 16) & 16383) + 2;
        if (type == 1 || size > n) { ++s.malformed; break; }
        if (type == 3) ++s.op[op];
        p += size; n -= size;
    }
}
inline void Submit(unsigned count, const std::uint32_t* const* dcb, const std::uint32_t* ds,
                   const std::uint32_t* const* ccb, const std::uint32_t* cs, bool flip) {
    if (!Enabled()) return;
    const auto begin = Clock::now();
    Local s;
    for (unsigned i=0; i<count; ++i) {
        if (ds[i]) { ++s.dcb; Scan(s,dcb[i],ds[i] >> 2); }
        if (ccb && cs && cs[i]) { ++s.ccb; Scan(s,ccb[i],cs[i] >> 2); }
    }
    const auto scan_end = Clock::now();
    auto& g=Get(); std::lock_guard lock(g.mutex);
    ++g.submissions; g.flips += flip; g.dcbs += s.dcb; g.ccbs += s.ccb;
    g.words += s.words; g.malformed += s.malformed; g.skipped += s.skipped;
    g.scan_ns += static_cast<U64>(std::chrono::duration_cast<std::chrono::nanoseconds>(scan_end-begin).count());
    for (unsigned i=0;i<256;++i) g.submitted[i] += s.op[i];
    if (!g.attempted) {
        g.attempted=true; fopen_s(&g.file, std::getenv("SHADPS4_PM4_CSV"), "w");
        if (g.file) {
            std::fprintf(g.file,"elapsed_ms,window_ms,unix_ms,submissions,flips,dcb,ccb,dwords,malformed,skipped,scan_ns");
            for (unsigned i=0;i<256;++i) std::fprintf(g.file,",top_%02x",i);
            for (unsigned i=0;i<256;++i) std::fprintf(g.file,",exec_%02x",i);
            for (unsigned i=0;i<256;++i) std::fprintf(g.file,",samples_%02x,ns_%02x",i,i);
            std::fprintf(g.file,",submit_wait_samples,submit_wait_ns,gpu_cpu_user_100ns,gpu_cpu_kernel_100ns,pipeline_lookups,pipeline_hits,pipeline_binds,pipeline_binds_skipped\n");
        }
    }
    auto now=Clock::now();
    if (!g.file || now-g.last < std::chrono::seconds(1)) return;
    const auto ms=[](auto d) { return static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(d).count()); };
    std::fprintf(g.file,"%lld,%lld,%lld,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu",ms(now-g.start),ms(now-g.last),ms(std::chrono::system_clock::now().time_since_epoch()),
                 g.submissions,g.flips,g.dcbs,g.ccbs,g.words,g.malformed,g.skipped,g.scan_ns);
    for (auto& v:g.submitted) { std::fprintf(g.file,",%llu",v); v=0; }
    for (auto& v:g.executed) std::fprintf(g.file,",%llu",v.exchange(0,std::memory_order_relaxed));
    for (unsigned i=0;i<256;++i) std::fprintf(g.file,",%llu,%llu",g.samples[i].exchange(0,std::memory_order_relaxed),g.sample_ns[i].exchange(0,std::memory_order_relaxed));
    std::fprintf(g.file,",%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu\n",g.wait_samples.exchange(0,std::memory_order_relaxed),g.wait_ns.exchange(0,std::memory_order_relaxed),g.gpu_cpu_user_100ns.exchange(0,std::memory_order_relaxed),g.gpu_cpu_kernel_100ns.exchange(0,std::memory_order_relaxed),g.pipeline_lookups.exchange(0,std::memory_order_relaxed),g.pipeline_hits.exchange(0,std::memory_order_relaxed),g.pipeline_binds.exchange(0,std::memory_order_relaxed),g.pipeline_binds_skipped.exchange(0,std::memory_order_relaxed));
    std::fflush(g.file);
    g.submissions=g.flips=g.dcbs=g.ccbs=g.words=g.malformed=g.skipped=g.scan_ns=0; g.last=now;
}
}
