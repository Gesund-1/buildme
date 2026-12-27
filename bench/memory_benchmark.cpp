#include "tensor.h"
#include "memory_pool.h"
#include "memory_profiler.h"
#include "cpu_backend.h"

#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <stdexcept>

using namespace nm;

using Clock = std::chrono::steady_clock;

static double elapsed_ms(Clock::time_point start,
                         Clock::time_point finish) {
    return std::chrono::duration<double, std::milli>(
        finish - start
    ).count();
}

static bool benchmark_tensor(size_t elements, int repetitions) {
    Tensor a({elements}, 1.25f);
    Tensor b({elements}, 0.75f);

    std::cout << "\nTensor operations\n";

    // Normal allocation.
    MemoryProfiler::reset();

    auto start = Clock::now();

    double checksum = 0.0;

    for (int i = 0; i < repetitions; ++i) {
        Tensor result = add(a, b);
        checksum += result.at(0);
    }

    auto finish = Clock::now();

    double normal_ms = elapsed_ms(start, finish);

    MemorySnapshot normal_memory = MemoryProfiler::snapshot();

    // In-place operation.
    Tensor inplace({elements}, 1.25f);

    MemoryProfiler::reset();

    start = Clock::now();

    for (int i = 0; i < repetitions; ++i) {
        inplace.add_inplace(b);
        checksum += inplace.at(0);
    }

    finish = Clock::now();

    double inplace_ms = elapsed_ms(start, finish);

    MemorySnapshot inplace_memory = MemoryProfiler::snapshot();

    std::cout << "Normal add average: "
              << normal_ms / repetitions << " ms\n";

    std::cout << "In-place add average: "
              << inplace_ms / repetitions << " ms\n";

    std::cout << "Normal allocation events: "
              << normal_memory.allocation_events << "\n";

    std::cout << "In-place allocation events: "
              << inplace_memory.allocation_events << "\n";

    std::cout << "Normal peak logical bytes: "
              << normal_memory.peak_bytes << "\n";

    std::cout << "In-place peak logical bytes: "
              << inplace_memory.peak_bytes << "\n";

    std::cout << "Checksum: " << checksum << "\n";

    return normal_ms >= 0.0 && inplace_ms >= 0.0;
}

static bool benchmark_reuse(size_t elements, int repetitions) {
    std::cout << "\nTensor buffer reuse\n";

    Tensor source({elements}, 2.0f);
    Tensor target({elements}, 0.0f);

    MemoryProfiler::reset();

    auto start = Clock::now();

    for (int i = 0; i < repetitions; ++i) {
        target.resize_for_reuse({elements}, 0.0f);

        for (size_t j = 0; j < elements; ++j) {
            target.at(j) = source.at(j);
        }
    }

    auto finish = Clock::now();

    double reuse_ms = elapsed_ms(start, finish);

    MemorySnapshot reuse_memory = MemoryProfiler::snapshot();

    // Repeated fresh Tensor allocation.
    MemoryProfiler::reset();

    start = Clock::now();

    double checksum = 0.0;

    for (int i = 0; i < repetitions; ++i) {
        Tensor temporary({elements}, 0.0f);

        for (size_t j = 0; j < elements; ++j) {
            temporary.at(j) = source.at(j);
        }

        checksum += temporary.at(0);
    }

    finish = Clock::now();

    double fresh_ms = elapsed_ms(start, finish);

    MemorySnapshot fresh_memory = MemoryProfiler::snapshot();

    std::cout << "Fresh allocation average: "
              << fresh_ms / repetitions << " ms\n";

    std::cout << "Buffer reuse average: "
              << reuse_ms / repetitions << " ms\n";

    std::cout << "Fresh allocation events: "
              << fresh_memory.allocation_events << "\n";

    std::cout << "Reuse allocation events: "
              << reuse_memory.allocation_events << "\n";

    std::cout << "Fresh allocated bytes: "
              << fresh_memory.total_allocated_bytes << "\n";

    std::cout << "Reuse allocated bytes: "
              << reuse_memory.total_allocated_bytes << "\n";

    std::cout << "Checksum: " << checksum << "\n";

    return fresh_ms >= 0.0 && reuse_ms >= 0.0;
}

static bool benchmark_pool(size_t bytes, int repetitions) {
    std::cout << "\nMemory Pool\n";

    MemoryPool pool;

    // Fresh allocation and release.
    auto start = Clock::now();

    for (int i = 0; i < repetitions; ++i) {
        void* pointer = ::operator new(bytes);
        ::operator delete(pointer);
    }

    auto finish = Clock::now();

    double fresh_ms = elapsed_ms(start, finish);

    // Pool allocation and reuse.
    start = Clock::now();

    for (int i = 0; i < repetitions; ++i) {
        void* pointer = pool.allocate(bytes);
        pool.deallocate(pointer);
    }

    finish = Clock::now();

    double pool_ms = elapsed_ms(start, finish);

    MemoryPoolStats stats = pool.stats();

    std::cout << "System allocation average: "
              << fresh_ms / repetitions << " ms\n";

    std::cout << "Pool allocation average: "
              << pool_ms / repetitions << " ms\n";

    std::cout << "Reserved bytes: "
              << stats.reserved_bytes << "\n";

    std::cout << "Reuse count: "
              << stats.reuse_count << "\n";

    std::cout << "Allocation requests: "
              << stats.allocation_requests << "\n";

    return stats.reuse_count ==
           static_cast<uint64_t>(repetitions - 1);
}

int main(int argc, char** argv) {
    size_t elements = 4096;
    int repetitions = 100;

    if (argc > 1) {
        elements = std::strtoul(argv[1], nullptr, 10);
    }

    if (argc > 2) {
        repetitions = std::atoi(argv[2]);
    }

    if (elements == 0 || elements > 1000000 ||
        repetitions < 2 || repetitions > 10000) {
        std::cerr << "Invalid benchmark parameters\n";
        return 1;
    }

    std::cout << std::fixed << std::setprecision(6);

    std::cout << "GeMind Memory Benchmark\n";
    std::cout << "Backend: " << cpu::backend_name() << "\n";
    std::cout << "Elements: " << elements << "\n";
    std::cout << "Repetitions: " << repetitions << "\n";

    bool tensor_ok = benchmark_tensor(elements, repetitions);
    bool reuse_ok = benchmark_reuse(elements, repetitions);
    bool pool_ok = benchmark_pool(
        elements * sizeof(float),
        repetitions
    );

    bool passed = tensor_ok && reuse_ok && pool_ok;

    std::cout << "\nMemory benchmark result: "
              << (passed ? "PASS" : "FAIL")
              << "\n";

    return passed ? 0 : 1;
}
