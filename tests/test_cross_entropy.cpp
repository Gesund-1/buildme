#include "autograd.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void near(float actual, float expected, const char* message) {
    if (std::fabs(actual - expected) > 0.0001f) {
        std::cerr << message
                  << ": actual=" << actual
                  << ", expected=" << expected << '\n';

        throw std::runtime_error("Value mismatch");
    }
}

int main() {
    try {
        using namespace nm;
        using namespace nm::autograd;

        // Test 1: Loss and gradient.
        {
            Variable logits(
                Tensor({3}, {2.0f, 1.0f, 0.0f})
            );

            Variable loss = cross_entropy(logits, 0);

            check(
                loss.data().numel() == 1,
                "Loss must be scalar"
            );

            near(
                loss.data().at(0),
                0.40760595f,
                "Cross entropy loss"
            );

            loss.backward();

            near(logits.grad().at(0), -0.334759f, "Gradient 0");
            near(logits.grad().at(1), 0.244728f, "Gradient 1");
            near(logits.grad().at(2), 0.090031f, "Gradient 2");
        }

        // Test 2: Correct target produces lower loss.
        {
            Variable correct(
                Tensor({3}, {10.0f, 0.0f, 0.0f})
            );

            Variable incorrect(
                Tensor({3}, {0.0f, 10.0f, 0.0f})
            );

            Variable good_loss = cross_entropy(correct, 0);
            Variable bad_loss = cross_entropy(incorrect, 0);

            check(
                good_loss.data().at(0) < bad_loss.data().at(0),
                "Correct prediction should have lower loss"
            );
        }

        // Test 3: Large logits remain numerically stable.
        {
            Variable logits(
                Tensor({3}, {1000.0f, 999.0f, 998.0f})
            );

            Variable loss = cross_entropy(logits, 0);

            check(
                std::isfinite(loss.data().at(0)),
                "Large logits loss must be finite"
            );

            loss.backward();

            for (float value : logits.grad().data()) {
                check(
                    std::isfinite(value),
                    "Large logits gradient must be finite"
                );
            }
        }

        // Test 4: Invalid target must be rejected.
        {
            bool rejected = false;

            try {
                Variable logits(Tensor({2}, {1.0f, 2.0f}));
                cross_entropy(logits, 2);
            } catch (const std::out_of_range&) {
                rejected = true;
            }

            check(rejected, "Invalid target was not rejected");
        }

        // Test 5: Invalid dimensions must be rejected.
        {
            bool rejected = false;

            try {
                Variable logits(Tensor({2, 2}, {1, 2, 3, 4}));
                cross_entropy(logits, 0);
            } catch (const std::invalid_argument&) {
                rejected = true;
            }

            check(rejected, "Invalid dimensions were not rejected");
        }

        std::cout << "All cross entropy tests passed.\n";
        return 0;

    } catch (const std::exception& error) {
        std::cerr << "TEST FAILED: "
                  << error.what() << '\n';
        return 1;
    }
}
