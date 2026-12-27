#include "training.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

int main() {
    try {
        using namespace nm;
        using namespace nm::autograd;

        Variable input(
            Tensor({2, 2}, {1, 0, 0, 1}),
            false
        );

        Variable weight(
            Tensor({2, 1}, {0.2f, -0.1f})
        );

        Variable bias(
            Tensor({1}, {0.05f})
        );

        training::TrainingConfig config;
        config.learning_rate = 0.05f;

        training::TrainingEngine engine(config);
        engine.add_parameter(weight);
        engine.add_parameter(bias);

        const float initial_weight = weight.data().at(0);

        for (int i = 0; i < 100; ++i) {
            Variable prediction = linear(input, weight, bias);
            Variable loss = mean(multiply(prediction, prediction));

            float loss_value = 0.0f;
            std::string error;

            check(
                engine.train_loss(loss, &loss_value, &error),
                error.c_str()
            );
        }

        check(engine.steps() == 100, "Adam step count incorrect");
        check(engine.parameter_count() == 2, "Parameter count incorrect");

        check(
            std::fabs(weight.data().at(0) - initial_weight) > 0.001f,
            "Weight was not updated"
        );

        std::cout << "Training steps: " << engine.steps() << '\n';
        std::cout << "Updated weight: " << weight.data().at(0) << '\n';
        std::cout << "All Training tests passed.\n";

    } catch (const std::exception& exception) {
        std::cerr << "TEST FAILED: " << exception.what() << '\n';
        return 1;
    }

    return 0;
}
