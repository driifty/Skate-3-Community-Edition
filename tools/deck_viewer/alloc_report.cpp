// ==== memory ==== (research/PERFORMANCE.md "Memory") SKATE3_ALLOC_REPORT_MB=N: every operator new of N MB or more is
// remembered with its call stack until it is deleted, and every SKATE3_ALLOC_REPORT_SECONDS (default 20) a worker prints the
// live ones grouped by call stack (ALLOC_REPORT lines, biggest first). Smaller allocations are sampled: one in every
// SKATE3_ALLOC_REPORT_SAMPLE_KB (default 512) allocated bytes is remembered for that many bytes, so many small objects of one
// stack show at about their live size ("~" groups). Off (the default): operator new / delete cost one relaxed load more than the
// CRT's. Only operator new is seen (not malloc, HeapAlloc or the driver's own memory).
#include <windows.h>
#include <dbghelp.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <thread>
#pragma comment(lib, "dbghelp.lib")

namespace {
constexpr int kFrames = 24;
constexpr std::size_t kSlots = 1u << 16; // power of two
struct Record {
    void* ptr;
    std::size_t size; // the allocation's size, or the sample interval for a sampled one
    bool sampled;
    int frames;
    void* stack[kFrames];
};
Record g_table[kSlots]; // linear probing on ptr, backward-shift deletion (no tombstones)
SRWLOCK g_lock = SRWLOCK_INIT;
std::atomic<std::size_t> g_threshold{0};
std::size_t g_sample = 0;
thread_local std::int64_t t_budget = 0;
std::atomic<std::size_t> g_live{0};
std::size_t g_dropped = 0;

std::size_t slot_of(const void* p) { return (static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(p) >> 4) * 0x9E3779B97F4A7C15ull) >> (64 - 16); }

void remember(void* p, std::size_t size, bool sampled) {
    Record r{};
    r.ptr = p;
    r.size = size;
    r.sampled = sampled;
    r.frames = CaptureStackBackTrace(2, kFrames, r.stack, nullptr);
    AcquireSRWLockExclusive(&g_lock);
    if (g_live.load(std::memory_order_relaxed) + 1 >= kSlots / 2) ++g_dropped;
    else {
        std::size_t i = slot_of(p);
        while (g_table[i].ptr) i = (i + 1) & (kSlots - 1);
        g_table[i] = r;
        g_live.fetch_add(1, std::memory_order_relaxed);
    }
    ReleaseSRWLockExclusive(&g_lock);
}

void forget(void* p) {
    AcquireSRWLockExclusive(&g_lock);
    std::size_t i = slot_of(p);
    while (g_table[i].ptr && g_table[i].ptr != p) i = (i + 1) & (kSlots - 1);
    if (g_table[i].ptr == p) {
        g_table[i].ptr = nullptr;
        g_live.fetch_sub(1, std::memory_order_relaxed);
        for (std::size_t j = (i + 1) & (kSlots - 1); g_table[j].ptr; j = (j + 1) & (kSlots - 1)) {
            const std::size_t home = slot_of(g_table[j].ptr);
            // move j back into the hole at i when its home slot is not in (i, j] (cyclically)
            const bool between = i <= j ? (home > i && home <= j) : (home > i || home <= j);
            if (!between) {
                g_table[i] = g_table[j];
                g_table[j].ptr = nullptr;
                i = j;
            }
        }
    }
    ReleaseSRWLockExclusive(&g_lock);
}

struct Group {
    std::size_t bytes, count;
    const Record* sample;
    bool sampled;
};

void report() {
    // Copy the table out (malloc: no operator new while the lock is held), then group by stack with no lock.
    auto* copy = static_cast<Record*>(std::malloc(sizeof(g_table)));
    auto* groups = static_cast<Group*>(std::malloc(sizeof(Group) * kSlots));
    if (!copy || !groups) { std::free(copy); std::free(groups); return; }
    AcquireSRWLockShared(&g_lock);
    std::memcpy(copy, g_table, sizeof(g_table));
    const std::size_t dropped = g_dropped;
    ReleaseSRWLockShared(&g_lock);
    std::size_t n = 0, total = 0, records = 0, sampled = 0;
    for (std::size_t i = 0; i < kSlots; ++i) {
        const Record& r = copy[i];
        if (!r.ptr) continue;
        ++records;
        (r.sampled ? sampled : total) += r.size;
        std::size_t g = 0;
        for (; g < n; ++g)
            if (groups[g].sampled == r.sampled && groups[g].sample->frames == r.frames &&
                std::memcmp(groups[g].sample->stack, r.stack, sizeof(void*) * r.frames) == 0) break;
        if (g == n) groups[n++] = Group{0, 0, &r, r.sampled};
        groups[g].bytes += r.size;
        ++groups[g].count;
    }
    for (std::size_t a = 1; a < n; ++a) // insertion sort, biggest first
        for (std::size_t b = a; b > 0 && groups[b].bytes > groups[b - 1].bytes; --b) std::swap(groups[b], groups[b - 1]);
    static bool symbols = [] {
        SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES);
        char directory[MAX_PATH]{}; // the exe's .pdb sits next to it (the working directory is elsewhere)
        const DWORD length = GetModuleFileNameA(nullptr, directory, MAX_PATH);
        if (char* slash = length ? std::strrchr(directory, '\\') : nullptr) *slash = 0;
        return SymInitialize(GetCurrentProcess(), directory[0] ? directory : nullptr, TRUE) != FALSE;
    }();
    std::printf("ALLOC_REPORT live: %zu MB in allocations of >= %zu MB, ~%zu MB sampled from smaller ones; %zu records, %zu stacks "
                "(dropped %zu)\n", total >> 20, g_threshold.load() >> 20, sampled >> 20, records, n, dropped);
    alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 512];
    for (std::size_t g = 0; g < n && g < 60; ++g) {
        if (groups[g].bytes < (4u << 20)) break;
        std::printf("ALLOC_REPORT %s%zu MB in %zu:", groups[g].sampled ? "~" : "", groups[g].bytes >> 20, groups[g].count);
        int shown = 0;
        for (int f = 0; f < groups[g].sample->frames && shown < 7; ++f) {
            const auto address = reinterpret_cast<DWORD64>(groups[g].sample->stack[f]);
            auto* s = reinterpret_cast<SYMBOL_INFO*>(buffer);
            std::memset(buffer, 0, sizeof(buffer));
            s->SizeOfStruct = sizeof(SYMBOL_INFO);
            s->MaxNameLen = 511;
            DWORD64 displacement = 0;
            if (symbols && SymFromAddr(GetCurrentProcess(), address, &displacement, s)) {
                // std:: / allocator frames say nothing about who holds the memory
                if (std::strncmp(s->Name, "std::", 5) == 0 || std::strstr(s->Name, "operator new")) continue;
                IMAGEHLP_LINE64 line{};
                line.SizeOfStruct = sizeof(line);
                DWORD column = 0;
                if (SymGetLineFromAddr64(GetCurrentProcess(), address, &column, &line)) {
                    const char* file = std::strrchr(line.FileName, '\\');
                    std::printf(" <- %.120s (%s:%lu)", s->Name, file ? file + 1 : line.FileName, line.LineNumber);
                } else std::printf(" <- %.120s", s->Name);
            } else std::printf(" <- %p", groups[g].sample->stack[f]);
            ++shown;
        }
        std::printf("\n");
    }
    std::fflush(stdout);
    std::free(groups);
    std::free(copy);
}

struct Start {
    Start() {
        char value[32]{};
        if (!GetEnvironmentVariableA("SKATE3_ALLOC_REPORT_MB", value, sizeof(value))) return;
        const double mb = std::atof(value);
        if (mb <= 0) return;
        char every[32]{};
        double seconds = 20;
        if (GetEnvironmentVariableA("SKATE3_ALLOC_REPORT_SECONDS", every, sizeof(every)) && std::atof(every) > 0) seconds = std::atof(every);
        char sample[32]{};
        g_sample = 512 * 1024;
        if (GetEnvironmentVariableA("SKATE3_ALLOC_REPORT_SAMPLE_KB", sample, sizeof(sample))) g_sample = static_cast<std::size_t>(std::atof(sample) * 1024);
        g_threshold.store(static_cast<std::size_t>(mb * 1024 * 1024));
        std::thread([seconds] {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            for (;;) {
                Sleep(static_cast<DWORD>(seconds * 1000));
                report();
            }
        }).detach();
    }
} g_start;
} // namespace

void* operator new(std::size_t size) {
    void* p;
    while (!(p = std::malloc(size ? size : 1))) {
        if (const auto handler = std::get_new_handler()) handler();
        else throw std::bad_alloc();
    }
    const std::size_t threshold = g_threshold.load(std::memory_order_relaxed);
    if (threshold) {
        if (size >= threshold) remember(p, size, false);
        else if (g_sample && (t_budget -= static_cast<std::int64_t>(size)) <= 0) {
            t_budget += static_cast<std::int64_t>(g_sample);
            remember(p, g_sample, true);
        }
    }
    return p;
}

void operator delete(void* p) noexcept {
    if (p && g_live.load(std::memory_order_relaxed)) forget(p);
    std::free(p);
}
