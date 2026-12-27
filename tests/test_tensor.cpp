
#include "tensor.h"

#include <iostream>
#include <cmath>
#include <stdexcept>

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void near(
    float actual,
    float expected,
    const char* message
) {
    check(
        std::fabs(actual - expected) < 0.0001f,
        message
    );
}

int main() {
    try {
        // Tensor creation
        nm::Tensor a({2, 2}, {1, 2, 3, 4});
        check(a.numel() == 4, "Tensor size failed");

        // Addition
        nm::Tensor b({2, 2}, {5, 6, 7, 8});
        nm::Tensor sum = nm::add(a, b);

        near(sum.at2d(0, 0), 6, "Addition failed");
        near(sum.at2d(1, 1), 12, "Addition failed");

        // Element multiplication
        nm::Tensor product = nm::multiply(a, b);

        near(product.at2d(0, 0), 5, "Multiply failed");
        near(product.at2d(1, 1), 32, "Multiply failed");

        // Matrix multiplication
        nm::Tensor matrix = nm::matmul(a, b);

        near(matrix.at2d(0, 0), 19, "Matmul failed");
        near(matrix.at2d(0, 1), 22, "Matmul failed");
        near(matrix.at2d(1, 0), 43, "Matmul failed");
        near(matrix.at2d(1, 1), 50, "Matmul failed");

        // Transpose
        nm::Tensor transposed = nm::transpose(a);

        near(transposed.at2d(0, 1), 3, "Transpose failed");
        near(transposed.at2d(1, 0), 2, "Transpose failed");

        // Softmax
        nm::Tensor probabilities =
            nm::softmax(nm::Tensor({3}, {1, 2, 3}));

        float total = 0.0f;

        for (float value : probabilities.data()) {
            total += value;
        }

        near(total, 1.0f, "Softmax sum failed");

        // Shape mismatch
        bool rejected = false;

        try {
            nm::Tensor wrong({3}, 1.0f);
            nm::add(a, wrong);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }

        check(rejected, "Shape validation failed");

        std::cout << "All tensor tests passed.\n";
        return 0;

    } catch (const std::exception& error) {
        std::cerr << "TEST FAILED: "
                  << error.what() << '\n';
        return 1;
    }
}
