#include "tensor.h"
#include "cpu_backend.h"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace nm;

static int passed = 0;
static int failed = 0;

void check(bool condition, const std::string& name) {
    if (condition) {
        ++passed;
        std::cout << "[PASS] " << name << "\n";
    } else {
        ++failed;
        std::cout << "[FAIL] " << name << "\n";
    }
}

bool close(float a, float b, float tolerance = 1e-4f) {
    return std::fabs(a - b) <= tolerance;
}

int main() {
    std::cout << "NanoMind CPU Backend Tests\n";
    std::cout << "===========================\n";

    std::cout << "Backend: " << cpu::backend_name() << "\n";

    Tensor a(
        {2, 3},
        {
            1.0f, 2.0f, 3.0f,
            4.0f, 5.0f, 6.0f
        }
    );

    Tensor b(
        {3, 2},
        {
            7.0f, 8.0f,
            9.0f, 10.0f,
            11.0f, 12.0f
        }
    );

    Tensor result = matmul(a, b);

    check(
        result.shape() == std::vector<size_t>({2, 2}),
        "Matrix output shape"
    );

    check(
        close(result.at2d(0, 0), 58.0f) &&
        close(result.at2d(0, 1), 64.0f) &&
        close(result.at2d(1, 0), 139.0f) &&
        close(result.at2d(1, 1), 154.0f),
        "Matrix multiplication values"
    );

    Tensor c({3, 5}, 0.5f);
    Tensor d({5, 7}, 0.25f);

    Tensor larger = matmul(c, d);

    bool correct = larger.shape() == std::vector<size_t>({3, 7});

    for (float value : larger.data()) {
        if (!close(value, 0.625f)) {
            correct = false;
        }
    }

    check(correct, "Non-multiple-of-four column dimensions");

    bool invalid_rejected = false;

    try {
        Tensor bad_a({2, 3}, 1.0f);
        Tensor bad_b({4, 2}, 1.0f);
        (void)matmul(bad_a, bad_b);
    } catch (const std::invalid_argument&) {
        invalid_rejected = true;
    }

    check(invalid_rejected, "Reject invalid matrix dimensions");

    check(
        cpu::neon_enabled() ||
        std::string(cpu::backend_name()) == "Portable C++",
        "Backend identification"
    );

    std::cout << "===========================\n";
    std::cout << "Passed: " << passed << "\n";
    std::cout << "Failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}
