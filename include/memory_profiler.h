#ifndef NANOMIND_MEMORY_PROFILER_H
#define NANOMIND_MEMORY_PROFILER_H

#include <cstddef>
#include <cstdint>

namespace nm {

struct MemorySnapshot {
    uint64_t total_allocated_bytes = 0;
    uint64_t total_freed_bytes = 0;
    uint64_t current_bytes = 0;
    uint64_t peak_bytes = 0;
    uint64_t allocation_events = 0;
    uint64_t free_events = 0;
};

class MemoryProfiler {
public:
    static void record_allocation(size_t bytes);
    static void record_deallocation(size_t bytes);

    static MemorySnapshot snapshot();
    static void reset();

private:
    MemoryProfiler() = delete;
};

}

#endif
