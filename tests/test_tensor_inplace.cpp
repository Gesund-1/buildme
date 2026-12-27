#include "tensor.h"
#include "memory_profiler.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void check_near(float actual, float expected, float tolerance = 0.0001f) {
    check(
        std::fabs(actual - expected) <= tolerance,
        "Tensor value mismatch"
    );
}

int main() {
    try {
        using namespace nm;

        Tensor a({2, 2}, std::vector<float>{1, 2, 3, 4});
        Tensor b({2, 2}, std::vector<float>{5, 6, 7, 8});

        MemorySnapshot before = MemoryProfiler::snapshot();

        a.add_inplace(b);

        check_near(a.at(0), 6);
        check_near(a.at(1), 8);
        check_near(a.at(2), 10);
        check_near(a.at(3), 12);

        a.multiply_inplace(b);

        check_near(a.at(0), 30);
        check_near(a.at(1), 48);
        check_near(a.at(2), 70);
        check_near(a.at(3), 96);

        a.scale_inplace(0.5f);

        check_near(a.at(0), 15);
        check_near(a.at(1), 24);
        check_near(a.at(2), 35);
        check_near(a.at(3), 48);

        MemorySnapshot after = MemoryProfiler::snapshot();

        check(
            before.allocation_events == after.allocation_events,
            "In-place operations must not allocate Tensor storage"
        );

        check(
            before.current_bytes == after.current_bytes,
            "In-place operations changed tracked memory"
        );

        // Self-aliasing
        Tensor c({2}, std::vector<float>{3, 4});
        c.multiply_inplace(c);

        check_near(c.at(0), 9);
        check_near(c.at(1), 16);

        c.add_inplace(c);

        check_near(c.at(0), 18);
        check_near(c.at(1), 32);

        // Shape mismatch
        bool add_failed = false;

        try {
            Tensor wrong({3}, 1.0f);
            a.add_inplace(wrong);
        } catch (const std::invalid_argument&) {
            add_failed = true;
        }

        check(add_failed, "In-place add must reject shape mismatch");

        bool multiply_failed = false;

        try {
            Tensor wrong({3}, 1.0f);
            a.multiply_inplace(wrong);
        } catch (const std::invalid_argument&) {
            multiply_failed = true;
        }

        check(
            multiply_failed,
            "In-place multiply must reject shape mismatch"
        );

        std::cout << "Tensor In-place tests passed\n";
        return 0;

    } catch (const std::exception& error) {
        std::cerr << "Test failed: " << error.what() << '\n';
        return 1;
    }
}
