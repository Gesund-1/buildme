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
        throw std::runtime_error("Linear test failed");
    }
}

int main() {
    try {
        using namespace nm;
        using namespace nm::autograd;

        Variable input(Tensor(
            {2, 2},
            {1.0f, 2.0f, 3.0f, 4.0f}
        ));

        Variable weight(Tensor(
            {2, 2},
            {1.0f, 2.0f, 3.0f, 4.0f}
        ));

        Variable bias(Tensor(
            {2},
            {0.5f, -0.5f}
        ));

        Variable output = linear(input, weight, bias);

        near(output.data().at2d(0, 0), 7.5f, "Output 00");
        near(output.data().at2d(0, 1), 9.5f, "Output 01");
        near(output.data().at2d(1, 0), 15.5f, "Output 10");
        near(output.data().at2d(1, 1), 21.5f, "Output 11");

        Variable loss = mean(output);
        loss.backward();

        near(input.grad().at2d(0, 0), 0.75f, "Input grad 00");
        near(input.grad().at2d(0, 1), 1.75f, "Input grad 01");
        near(input.grad().at2d(1, 0), 0.75f, "Input grad 10");
        near(input.grad().at2d(1, 1), 1.75f, "Input grad 11");

        near(weight.grad().at2d(0, 0), 1.0f, "Weight grad 00");
        near(weight.grad().at2d(0, 1), 1.0f, "Weight grad 01");
        near(weight.grad().at2d(1, 0), 1.5f, "Weight grad 10");
        near(weight.grad().at2d(1, 1), 1.5f, "Weight grad 11");

        near(bias.grad().at(0), 0.5f, "Bias grad 0");
        near(bias.grad().at(1), 0.5f, "Bias grad 1");

        bool rejected = false;

        try {
            Variable bad_input(Tensor({3, 2}, 1.0f));
            Variable bad_weight(Tensor({3, 2}, 1.0f));
            Variable bad_bias(Tensor({2}, 0.0f));

            linear(bad_input, bad_weight, bad_bias);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }

        check(rejected, "Invalid dimensions must be rejected");

        std::cout << "All Linear tests passed.\n";
        return 0;

    } catch (const std::exception& error) {
        std::cerr << "TEST FAILED: " << error.what() << '\n';
        return 1;
    }
}
