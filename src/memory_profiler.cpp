#include "memory_profiler.h"

#include <atomic>

namespace nm {
namespace {

std::atomic<uint64_t> total_allocated{0};
std::atomic<uint64_t> total_freed{0};
std::atomic<uint64_t> current_bytes{0};
std::atomic<uint64_t> peak_bytes{0};
std::atomic<uint64_t> allocation_events{0};
std::atomic<uint64_t> free_events{0};

void update_peak(uint64_t current) {
    uint64_t peak = peak_bytes.load(std::memory_order_relaxed);

    while (current > peak &&
           !peak_bytes.compare_exchange_weak(
               peak,
               current,
               std::memory_order_relaxed
           )) {
    }
}

}

void MemoryProfiler::record_allocation(size_t bytes) {
    if (bytes == 0) return;

    const uint64_t amount = static_cast<uint64_t>(bytes);

    total_allocated.fetch_add(amount, std::memory_order_relaxed);
    allocation_events.fetch_add(1, std::memory_order_relaxed);

    const uint64_t current =
        current_bytes.fetch_add(amount, std::memory_order_relaxed)
        + amount;

    update_peak(current);
}

void MemoryProfiler::record_deallocation(size_t bytes) {
    if (bytes == 0) return;

    const uint64_t amount = static_cast<uint64_t>(bytes);

    total_freed.fetch_add(amount, std::memory_order_relaxed);
    free_events.fetch_add(1, std::memory_order_relaxed);
    current_bytes.fetch_sub(amount, std::memory_order_relaxed);
}

MemorySnapshot MemoryProfiler::snapshot() {
    MemorySnapshot result;

    result.total_allocated_bytes =
        total_allocated.load(std::memory_order_relaxed);

    result.total_freed_bytes =
        total_freed.load(std::memory_order_relaxed);

    result.current_bytes =
        current_bytes.load(std::memory_order_relaxed);

    result.peak_bytes =
        peak_bytes.load(std::memory_order_relaxed);

    result.allocation_events =
        allocation_events.load(std::memory_order_relaxed);

    result.free_events =
        free_events.load(std::memory_order_relaxed);

    return result;
}

void MemoryProfiler::reset() {
    const uint64_t current =
        current_bytes.load(std::memory_order_relaxed);

    total_allocated.store(0, std::memory_order_relaxed);
    total_freed.store(0, std::memory_order_relaxed);
    allocation_events.store(0, std::memory_order_relaxed);
    free_events.store(0, std::memory_order_relaxed);

    peak_bytes.store(current, std::memory_order_relaxed);
}

}
