#include "quantized_backend.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

using namespace nm;

static int passed = 0;
static int failed = 0;

void check(bool condition, const std::string& name) {
    if (condition) {
        std::cout << "[PASS] " << name << "\n";
        ++passed;
    } else {
        std::cout << "[FAIL] " << name << "\n";
        ++failed;
    }
}

float max_error(const Tensor& a, const Tensor& b) {
    if (a.shape() != b.shape()) {
        return std::numeric_limits<float>::infinity();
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

Tensor reference_matmul(
    const Tensor& input,
    const QuantizedTensor& weights
) {
    Tensor restored({1}, 0.0f);
    std::string error;

    if (!Quantization::dequantize(weights, restored, &error)) {
        throw std::runtime_error(error);
    }

    return matmul(input, transpose(restored));
}

void test_int8_kernel() {
    Tensor weights(
        {3, 4},
        std::vector<float>{
            0.5f, -0.25f, 0.75f, 1.0f,
            -1.0f, 0.5f, 0.25f, -0.5f,
            0.125f, 0.25f, -0.75f, 0.5f
        }
    );

    Tensor input(
        {2, 4},
        std::vector<float>{
            1.0f, 2.0f, -1.0f, 0.5f,
            -0.5f, 1.5f, 2.0f, -1.0f
        }
    );

    QuantizedTensor quantized;
    Tensor output({1, 1}, 0.0f);
    std::string error;

    bool encoded = Quantization::quantize_int8(
        weights, quantized, &error
    );

    check(encoded, "Prepare INT8 weights");

    if (!encoded) {
        std::cout << error << "\n";
        return;
    }

    bool success = cpu::matmul_int8(
        input, quantized, output, &error
    );

    check(success, "INT8 direct matmul");

    if (!success) {
        std::cout << error << "\n";
        return;
    }

    Tensor reference = reference_matmul(input, quantized);

    check(
        output.shape() == std::vector<size_t>({2, 3}),
        "INT8 output shape"
    );

    check(
        max_error(output, reference) < 1e-5f,
        "INT8 matches dequantized reference"
    );
}

void test_int4_kernel() {
    Tensor weights(
        {3, 5},
        std::vector<float>{
            0.5f, -0.25f, 0.75f, 1.0f, -0.5f,
            -1.0f, 0.5f, 0.25f, -0.5f, 0.75f,
            0.125f, 0.25f, -0.75f, 0.5f, 1.0f
        }
    );

    Tensor input(
        {2, 5},
        std::vector<float>{
            1.0f, 2.0f, -1.0f, 0.5f, 0.25f,
            -0.5f, 1.5f, 2.0f, -1.0f, 0.75f
        }
    );

    QuantizedTensor quantized;
    Tensor output({1, 1}, 0.0f);
    std::string error;

    bool encoded = Quantization::quantize_int4(
        weights, quantized, &error
    );

    check(encoded, "Prepare INT4 weights");

    if (!encoded) {
        std::cout << error << "\n";
        return;
    }

    bool success = cpu::matmul_int4(
        input, quantized, output, &error
    );

    check(success, "INT4 direct matmul");

    if (!success) {
        std::cout << error << "\n";
        return;
    }

    Tensor reference = reference_matmul(input, quantized);

    check(
        output.shape() == std::vector<size_t>({2, 3}),
        "INT4 output shape"
    );

    check(
        max_error(output, reference) < 1e-5f,
        "INT4 matches dequantized reference"
    );
}

void test_invalid_inputs() {
    Tensor input(
        {2, 3},
        std::vector<float>{1, 2, 3, 4, 5, 6}
    );

    Tensor weights(
        {2, 4},
        std::vector<float>{1, 2, 3, 4, 5, 6, 7, 8}
    );

    QuantizedTensor q8;
    QuantizedTensor q4;

    Quantization::quantize_int8(weights, q8);
    Quantization::quantize_int4(weights, q4);

    Tensor output({1, 1}, 0.0f);

    check(
        !cpu::matmul_int4(input, q8, output),
        "INT4 rejects INT8 weights"
    );

    check(
        !cpu::matmul_int8(input, q4, output),
        "INT8 rejects INT4 weights"
    );

    Tensor wrong_input(
        {1, 5},
        std::vector<float>{1, 2, 3, 4, 5}
    );

    check(
        !cpu::matmul_int8(wrong_input, q8, output),
        "Reject mismatched dimensions"
    );

    Tensor non_finite(
        {1, 3},
        std::vector<float>{
            1.0f,
            std::numeric_limits<float>::quiet_NaN(),
            2.0f
        }
    );

    check(
        !cpu::matmul_int8(non_finite, q8, output),
        "Reject non-finite input"
    );

    QuantizedTensor corrupted = q8;
    corrupted.data.pop_back();

    check(
        !cpu::matmul_int8(input, corrupted, output),
        "Reject corrupted quantized weights"
    );
}

void test_zero_weights() {
    Tensor weights({2, 3}, 0.0f);
    Tensor input(
        {1, 3},
        std::vector<float>{1.0f, 2.0f, 3.0f}
    );

    QuantizedTensor q8;
    QuantizedTensor q4;

    Quantization::quantize_int8(weights, q8);
    Quantization::quantize_int4(weights, q4);

    Tensor output8({1, 1}, 0.0f);
    Tensor output4({1, 1}, 0.0f);

    bool a = cpu::matmul_int8(input, q8, output8);
    bool b = cpu::matmul_int4(input, q4, output4);

    check(a && b, "Zero weight kernels execute");

    if (a && b) {
        check(
            output8.at(0) == 0.0f &&
            output4.at(0) == 0.0f,
            "Zero weights produce zero output"
        );
    }
}

int main() {
    std::cout << "NanoMind Quantized Backend Tests\n";
    std::cout << "================================\n";

    test_int8_kernel();
    test_int4_kernel();
    test_invalid_inputs();
    test_zero_weights();

    std::cout << "\n================================\n";
    std::cout << "Passed: " << passed << "\n";
    std::cout << "Failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}
