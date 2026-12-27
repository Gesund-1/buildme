#include "autograd.h"

#include <cmath>
#include <iostream>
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
    if (std::fabs(actual - expected) > 0.0001f) {
        std::cerr << message
                  << " | actual=" << actual
                  << " expected=" << expected << '\n';

        throw std::runtime_error("Gradient value mismatch");
    }
}

int main() {
    try {
        using namespace nm;
        using namespace nm::autograd;

        // Test 1: Addition gradient.
        {
            Variable a(Tensor({2}, {2.0f, 4.0f}));
            Variable b(Tensor({2}, {3.0f, 5.0f}));

            Variable loss = mean(add(a, b));
            loss.backward();

            near(a.grad().at(0), 0.5f, "Add gradient A0");
            near(a.grad().at(1), 0.5f, "Add gradient A1");
            near(b.grad().at(0), 0.5f, "Add gradient B0");
            near(b.grad().at(1), 0.5f, "Add gradient B1");
        }

        // Test 2: Element-wise multiplication gradient.
        {
            Variable a(Tensor({2}, {2.0f, 4.0f}));
            Variable b(Tensor({2}, {3.0f, 5.0f}));

            Variable loss = mean(multiply(a, b));
            loss.backward();

            near(a.grad().at(0), 1.5f, "Multiply gradient A0");
            near(a.grad().at(1), 2.5f, "Multiply gradient A1");
            near(b.grad().at(0), 1.0f, "Multiply gradient B0");
            near(b.grad().at(1), 2.0f, "Multiply gradient B1");
        }

        // Test 3: Matrix multiplication gradient.
        {
            Variable a(Tensor(
                {2, 2},
                {1.0f, 2.0f, 3.0f, 4.0f}
            ));

            Variable b(Tensor(
                {2, 2},
                {5.0f, 6.0f, 7.0f, 8.0f}
            ));

            Variable loss = mean(matmul(a, b));
            loss.backward();

            near(a.grad().at2d(0, 0), 2.75f, "Matmul A00");
            near(a.grad().at2d(0, 1), 3.75f, "Matmul A01");
            near(a.grad().at2d(1, 0), 2.75f, "Matmul A10");
            near(a.grad().at2d(1, 1), 3.75f, "Matmul A11");

            near(b.grad().at2d(0, 0), 1.0f, "Matmul B00");
            near(b.grad().at2d(0, 1), 1.0f, "Matmul B01");
            near(b.grad().at2d(1, 0), 1.5f, "Matmul B10");
            near(b.grad().at2d(1, 1), 1.5f, "Matmul B11");
        }

        // Test 4: Shared graph gradient accumulation.
        {
            Variable x(Tensor({1}, {3.0f}));

            Variable y = add(x, x);
            Variable loss = mean(y);

            loss.backward();

            near(x.grad().at(0), 2.0f, "Shared graph accumulation");
        }

        // Test 5: Non-trainable input.
        {
            Variable a(Tensor({2}, {1.0f, 2.0f}), false);
            Variable b(Tensor({2}, {3.0f, 4.0f}), true);

            Variable loss = mean(multiply(a, b));
            loss.backward();

            near(a.grad().at(0), 0.0f, "Frozen gradient");
            near(b.grad().at(0), 0.5f, "Trainable gradient");
            near(b.grad().at(1), 1.0f, "Trainable gradient");
        }

        std::cout << "All autograd tests passed.\n";
        return 0;

    } catch (const std::exception& error) {
        std::cerr << "TEST FAILED: "
                  << error.what() << '\n';
        return 1;
    }
}
