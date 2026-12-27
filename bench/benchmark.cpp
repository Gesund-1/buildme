#include "tensor.h"
#include "cpu_backend.h"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <vector>

using namespace nm;

int main(int argc, char** argv) {
    size_t n = 128;
    int repetitions = 5;

    if (argc > 1) {
        long value = std::strtol(argv[1], nullptr, 10);

        if (value < 8 || value > 1024) {
            std::cerr << "Ukuran harus antara 8 dan 1024.\n";
            return 1;
        }

        n = static_cast<size_t>(value);
    }

    Tensor a({n, n});
    Tensor b({n, n});

    for (size_t i = 0; i < n * n; ++i) {
        a.at(i) = static_cast<float>(static_cast<int>(i % 17) - 8) * 0.01f;
        b.at(i) = static_cast<float>(static_cast<int>(i % 13) - 6) * 0.02f;
    }

    std::cout << "GeMind Matrix Benchmark\n";
    std::cout << "Backend: " << cpu::backend_name() << "\n";
    std::cout << "Matrix: " << n << " x " << n << "\n";
    std::cout << "Repetitions: " << repetitions << "\n";

    // Warm-up.
    Tensor warmup = matmul(a, b);
    (void)warmup;

    const auto start = std::chrono::steady_clock::now();

    float checksum = 0.0f;

    for (int r = 0; r < repetitions; ++r) {
        Tensor result = matmul(a, b);
        checksum += result.at(0);
    }

    const auto finish = std::chrono::steady_clock::now();

    double total_ms =
        std::chrono::duration<double, std::milli>(
            finish - start
        ).count();

    std::cout << "Total: " << total_ms << " ms\n";
    std::cout << "Average: "
              << total_ms / repetitions
              << " ms\n";

    std::cout << "Checksum: " << checksum << "\n";

    return 0;
}
