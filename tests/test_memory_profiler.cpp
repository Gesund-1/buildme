#include "memory_profiler.h"
#include "tensor.h"

#include <iostream>
#include <stdexcept>
#include <utility>

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

int main() {
    try {
        using namespace nm;

        MemoryProfiler::reset();

        {
            Tensor a({2, 3}, 1.0f);

            MemorySnapshot first = MemoryProfiler::snapshot();

            check(first.current_bytes == 24,
                  "Initial tensor memory incorrect");

            check(first.total_allocated_bytes == 24,
                  "Initial allocation counter incorrect");

            Tensor b(a);

            MemorySnapshot copied = MemoryProfiler::snapshot();

            check(copied.current_bytes == 48,
                  "Copy memory accounting incorrect");

            Tensor c(std::move(b));

            MemorySnapshot moved = MemoryProfiler::snapshot();

            check(moved.current_bytes == 48,
                  "Move constructor accounting incorrect");

            Tensor d({1}, 2.0f);

            check(
                MemoryProfiler::snapshot().current_bytes == 52,
                "Additional tensor memory incorrect"
            );

            d = a;

            MemorySnapshot assigned = MemoryProfiler::snapshot();

            check(
                assigned.current_bytes == 72,
                "Copy assignment accounting incorrect"
            );

            c = std::move(d);

            MemorySnapshot move_assigned =
                MemoryProfiler::snapshot();

            check(
                move_assigned.current_bytes == 48,
                "Move assignment accounting incorrect"
            );

            check(
                move_assigned.peak_bytes == 72,
                "Peak memory incorrect"
            );

            check(
                a.numel() == 6 && c.numel() == 6,
                "Tensor data corrupted by copy or move"
            );
        }

        MemorySnapshot final = MemoryProfiler::snapshot();

        check(
            final.current_bytes == 0,
            "Memory was not fully released"
        );

        check(
            final.total_allocated_bytes ==
                final.total_freed_bytes,
            "Allocated and freed byte counts differ"
        );

        check(
            final.allocation_events == 4,
            "Allocation event count incorrect"
        );

        check(
            final.free_events == 4,
            "Free event count incorrect"
        );

        check(
            final.peak_bytes == 72,
            "Final peak memory incorrect"
        );

        MemoryProfiler::reset();

        MemorySnapshot reset = MemoryProfiler::snapshot();

        check(reset.total_allocated_bytes == 0,
              "Reset allocation counter failed");

        check(reset.total_freed_bytes == 0,
              "Reset free counter failed");

        check(reset.current_bytes == 0,
              "Reset current memory failed");

        check(reset.peak_bytes == 0,
              "Reset peak memory failed");

        {
            Tensor x({4, 4}, 1.0f);
            Tensor y({4, 4}, 2.0f);

            Tensor z = add(x, y);

            check(z.numel() == 16,
                  "Tensor operation result incorrect");

            check(
                MemoryProfiler::snapshot().current_bytes == 192,
                "Tensor operation memory tracking failed"
            );
        }

        check(
            MemoryProfiler::snapshot().current_bytes == 0,
            "Operation tensors were not released"
        );

        std::cout << "Tensor allocation tracking: PASS\n";
        std::cout << "Copy constructor tracking: PASS\n";
        std::cout << "Move constructor tracking: PASS\n";
        std::cout << "Copy assignment tracking: PASS\n";
        std::cout << "Move assignment tracking: PASS\n";
        std::cout << "Peak memory tracking: PASS\n";
        std::cout << "Deallocation tracking: PASS\n";
        std::cout << "Profiler reset: PASS\n";
        std::cout << "Tensor operation tracking: PASS\n";
        std::cout << "All Memory Profiler tests passed.\n";

        return 0;

    } catch (const std::exception& e) {
        std::cerr << "Test failed: " << e.what() << "\n";
        return 1;
    }
}
