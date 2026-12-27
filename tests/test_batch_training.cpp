#include "training.h"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

int main() {
    try {
        using namespace nm;
        using namespace nm::autograd;

        Variable weight(Tensor({2, 1}, {0.2f, -0.1f}));
        Variable bias(Tensor({1}, 0.05f));

        training::TrainingConfig config;
        config.learning_rate = 0.05f;

        training::TrainingEngine engine(config);
        engine.add_parameter(weight);
        engine.add_parameter(bias);

        const float initial_weight = weight.data().at(0);

        Variable input1(Tensor({1, 2}, {1.0f, 0.0f}), false);
        Variable input2(Tensor({1, 2}, {0.0f, 1.0f}), false);
        Variable input3(Tensor({1, 2}, {1.0f, 1.0f}), false);

        Variable prediction1 = linear(input1, weight, bias);
        Variable prediction2 = linear(input2, weight, bias);
        Variable prediction3 = linear(input3, weight, bias);

        Variable loss1 = mean(multiply(prediction1, prediction1));
        Variable loss2 = mean(multiply(prediction2, prediction2));
        Variable loss3 = mean(multiply(prediction3, prediction3));

        const float expected_total =
            loss1.data().at(0) +
            loss2.data().at(0) +
            loss3.data().at(0);

        std::vector<Variable*> losses = {
            &loss1,
            &loss2,
            &loss3
        };

        training::TrainingResult result;
        std::string error;

        check(
            engine.train_batch(losses, &result, &error),
            error.c_str()
        );

        check(engine.steps() == 1,
              "Batch must perform exactly one Adam step");

        check(result.steps == 1,
              "Result step count is incorrect");

        check(result.samples == 3,
              "Batch sample count is incorrect");

        check(
            std::fabs(result.total_loss - expected_total) < 1e-5f,
            "Total loss is incorrect"
        );

        check(
            std::fabs(result.average_loss - expected_total / 3.0f) < 1e-5f,
            "Average loss is incorrect"
        );

        check(
            std::fabs(weight.data().at(0) - initial_weight) > 1e-5f,
            "Weight was not updated"
        );

        std::vector<Variable*> empty_batch;

        check(
            !engine.train_batch(empty_batch, &result, &error),
            "Empty batch should be rejected"
        );

        check(
            engine.steps() == 1,
            "Invalid batch must not update Adam"
        );

        std::cout << "Batch samples: " << result.samples << std::endl;
        std::cout << "Batch average loss: "
                  << result.average_loss << std::endl;
        std::cout << "Updated weight: "
                  << weight.data().at(0) << std::endl;
        std::cout << "Adam steps: " << engine.steps() << std::endl;
        std::cout << "All Batch Training tests passed." << std::endl;

    } catch (const std::exception& exception) {
        std::cerr << "Test failed: "
                  << exception.what() << std::endl;
        return 1;
    }

    return 0;
}
