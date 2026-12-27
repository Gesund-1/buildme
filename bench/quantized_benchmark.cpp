#include "quantization.h"
#include "cpu_backend.h"
#include "quantized_backend.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string>

using namespace nm;

static float max_error(const Tensor& a, const Tensor& b) {
    if (a.shape() != b.shape()) {
        return INFINITY;
    }

    float result = 0.0f;

    for (size_t i = 0; i < a.numel(); ++i) {
        result = std::max(
            result,
            std::fabs(a.at(i) - b.at(i))
        );
    }

    return result;
}

static bool run_benchmark(
    uint8_t bits,
    const Tensor& input,
    const Tensor& original_weights,
    int repetitions
) {
    std::string error;
    QuantizedTensor weights;

    bool quantized = bits == 8
        ? Quantization::quantize_int8(
            original_weights, weights, &error
        )
        : Quantization::quantize_int4(
            original_weights, weights, &error
        );

    if (!quantized) {
        std::cerr << "Quantization failed: "
                  << error << "\n";
        return false;
    }

    Tensor output({1}, 0.0f);

    auto execute = [&]() -> bool {
        if (bits == 8) {
            return cpu::matmul_int8(
                input, weights, output, &error
            );
        }

        return cpu::matmul_int4(
            input, weights, output, &error
        );
    };

    // Warm-up
    for (int i = 0; i < 2; ++i) {
        if (!execute()) {
            std::cerr << "Warm-up failed: "
                      << error << "\n";
            return false;
        }
    }

    const auto start =
        std::chrono::steady_clock::now();

    for (int i = 0; i < repetitions; ++i) {
        if (!execute()) {
            std::cerr << "Benchmark failed: "
                      << error << "\n";
            return false;
        }
    }

    const auto finish =
        std::chrono::steady_clock::now();

    const double total_ms =
        std::chrono::duration<double, std::milli>(
            finish - start
        ).count();

    const double average_ms =
        total_ms / repetitions;

    // Numerical reference
    Tensor restored({1}, 0.0f);

    if (!Quantization::dequantize(
            weights, restored, &error)) {
        std::cerr << "Dequantization failed: "
                  << error << "\n";
        return false;
    }

    Tensor reference = matmul(
        input,
        transpose(restored)
    );

    const float error_value =
        max_error(output, reference);

    double checksum = 0.0;

    for (size_t i = 0; i < output.numel(); ++i) {
        checksum += output.at(i);
    }

    std::cout << "\nINT" << static_cast<int>(bits)
              << " Benchmark\n";

    std::cout << "Average: "
              << average_ms << " ms\n";

    std::cout << "Total: "
              << total_ms << " ms\n";

    std::cout << "Checksum: "
              << checksum << "\n";

    std::cout << "Max reference error: "
              << error_value << "\n";

    std::cout << "Quantized storage: "
              << weights.storage_bytes()
              << " bytes\n";

    return std::isfinite(average_ms) &&
           std::isfinite(error_value);
}

int main(int argc, char** argv) {
    size_t rows = 32;
    size_t inner = 256;
    size_t cols = 256;
    int repetitions = 8;

    if (argc > 1) rows = std::strtoul(argv[1], nullptr, 10);
    if (argc > 2) inner = std::strtoul(argv[2], nullptr, 10);
    if (argc > 3) cols = std::strtoul(argv[3], nullptr, 10);
    if (argc > 4) repetitions = std::atoi(argv[4]);

    if (rows == 0 || inner == 0 || cols == 0 ||
        rows > 256 || inner > 1024 || cols > 1024 ||
        repetitions < 1 || repetitions > 100) {
        std::cerr << "Invalid benchmark dimensions.\n";
        return 1;
    }

    Tensor input({rows, inner});
    Tensor original_weights({cols, inner});

    // Deterministic input and weights.
    for (size_t i = 0; i < input.numel(); ++i) {
        input.at(i) =
            static_cast<float>(
                static_cast<int>(i % 29) - 14
            ) * 0.025f;
    }

    for (size_t i = 0; i < original_weights.numel(); ++i) {
        original_weights.at(i) =
            static_cast<float>(
                static_cast<int>(i % 31) - 15
            ) * 0.015f;
    }

    std::cout << std::fixed << std::setprecision(6);

    std::cout << "GeMind Quantized Benchmark\n";
    std::cout << "Backend: " << cpu::backend_name() << "\n";
    std::cout << "Input: " << rows << " x " << inner << "\n";
    std::cout << "Weights: " << cols << " x " << inner << "\n";
    std::cout << "Output: " << rows << " x " << cols << "\n";
    std::cout << "Repetitions: " << repetitions << "\n";

    const bool int8_ok = run_benchmark(
        8, input, original_weights, repetitions
    );

    const bool int4_ok = run_benchmark(
        4, input, original_weights, repetitions
    );

    std::cout << "\nBenchmark result: "
              << (int8_ok && int4_ok ? "PASS" : "FAIL")
              << "\n";

    return int8_ok && int4_ok ? 0 : 1;
}
