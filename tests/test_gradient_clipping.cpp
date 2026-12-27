#include "training.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace nm;
using namespace nm::autograd;
using namespace nm::training;

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

bool close(float a, float b, float tolerance = 0.001f) {
    return std::fabs(a - b) <= tolerance;
}

void test_clipping() {
    Variable parameter(Tensor({2}, {3.0f, 4.0f}));

    TrainingConfig config;
    config.learning_rate = 0.01f;
    config.max_gradient_norm = 1.0f;

    TrainingEngine engine(config);
    engine.add_parameter(parameter);

    Variable loss = mean(multiply(parameter, parameter));

    float loss_value = 0.0f;
    std::string error;

    check(
        engine.train_loss(loss, &loss_value, &error),
        "Training with clipping failed"
    );

    check(close(engine.gradient_norm(), 5.0f),
          "Original gradient norm should be 5");

    check(engine.gradient_clipped(),
          "Gradient should have been clipped");

    check(close(parameter.grad().at(0), 0.6f),
          "First clipped gradient should be 0.6");

    check(close(parameter.grad().at(1), 0.8f),
          "Second clipped gradient should be 0.8");

    check(close(
        std::sqrt(
            parameter.grad().at(0) * parameter.grad().at(0) +
            parameter.grad().at(1) * parameter.grad().at(1)
        ),
        1.0f
    ), "Clipped gradient norm should be 1");

    std::cout << "Gradient clipping: PASS\n";
}

void test_disabled_clipping() {
    Variable parameter(Tensor({2}, {3.0f, 4.0f}));

    TrainingConfig config;
    config.max_gradient_norm = 0.0f;

    TrainingEngine engine(config);
    engine.add_parameter(parameter);

    Variable loss = mean(multiply(parameter, parameter));

    std::string error;

    check(engine.train_loss(loss, nullptr, &error),
          "Training without clipping failed");

    check(close(engine.gradient_norm(), 5.0f),
          "Gradient norm should remain 5");

    check(!engine.gradient_clipped(),
          "Clipping should be disabled");

    check(close(parameter.grad().at(0), 3.0f),
          "First gradient should remain unchanged");

    check(close(parameter.grad().at(1), 4.0f),
          "Second gradient should remain unchanged");

    std::cout << "Disabled clipping: PASS\n";
}

void test_gradient_below_limit() {
    Variable parameter(Tensor({2}, {3.0f, 4.0f}));

    TrainingConfig config;
    config.max_gradient_norm = 10.0f;

    TrainingEngine engine(config);
    engine.add_parameter(parameter);

    Variable loss = mean(multiply(parameter, parameter));

    std::string error;

    check(engine.train_loss(loss, nullptr, &error),
          "Training below clipping limit failed");

    check(!engine.gradient_clipped(),
          "Gradient should not be clipped");

    check(close(parameter.grad().at(0), 3.0f),
          "Gradient should remain unchanged");

    std::cout << "Below clipping limit: PASS\n";
}

void test_invalid_limit() {
    TrainingConfig config;
    config.max_gradient_norm = -1.0f;

    bool rejected = false;

    try {
        TrainingEngine engine(config);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }

    check(rejected, "Negative clipping limit must be rejected");

    std::cout << "Invalid clipping limit: PASS\n";
}

int main() {
    try {
        test_clipping();
        test_disabled_clipping();
        test_gradient_below_limit();
        test_invalid_limit();

        std::cout << "All Gradient Clipping tests passed.\n";
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "TEST FAILED: " << exception.what() << "\n";
        return 1;
    }
}
