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

int main() {
    try {
        Variable input(
            Tensor({2, 1}, {1.0f, 2.0f}),
            false
        );

        Variable weight(Tensor({1, 1}, {0.5f}));
        Variable bias(Tensor({1}, {0.1f}));

        TrainingConfig training_config;
        training_config.learning_rate = 0.01f;

        TrainingEngine engine(training_config);

        engine.add_parameter(weight);
        engine.add_parameter(bias);

        SchedulerConfig scheduler_config;
        scheduler_config.type = SchedulerType::Step;
        scheduler_config.initial_learning_rate = 0.01f;
        scheduler_config.minimum_learning_rate = 0.0001f;
        scheduler_config.decay_factor = 0.5f;
        scheduler_config.step_size = 2;

        engine.set_scheduler(scheduler_config);

        for (size_t i = 0; i < 5; ++i) {
            Variable prediction = linear(input, weight, bias);
            Variable loss = mean(multiply(prediction, prediction));

            TrainingResult result;
            std::string error;

            check(
                engine.train_batch({&loss}, &result, &error),
                error.c_str()
            );

            const float expected =
                i < 2 ? 0.01f :
                i < 4 ? 0.005f :
                        0.0025f;

            check(
                std::fabs(result.learning_rate - expected) < 1e-7f,
                "Scheduler learning rate mismatch"
            );

            check(
                std::fabs(engine.current_learning_rate() - expected) < 1e-7f,
                "Adam learning rate mismatch"
            );

            check(
                result.steps == i + 1,
                "Training step count mismatch"
            );
        }

        check(engine.steps() == 5, "Final training step count incorrect");

        engine.clear_scheduler();

        check(
            std::fabs(engine.current_learning_rate() - 0.0025f) < 1e-7f,
            "Clearing scheduler changed current learning rate"
        );

        Variable prediction = linear(input, weight, bias);
        Variable loss = mean(multiply(prediction, prediction));

        std::string error;

        check(
            engine.train_loss(loss, nullptr, &error),
            error.c_str()
        );

        check(engine.steps() == 6, "Training after scheduler removal failed");

        std::cout << "Scheduler integration: PASS\n";
        std::cout << "Adam learning rate update: PASS\n";
        std::cout << "TrainingResult learning rate: PASS\n";
        std::cout << "Scheduler removal: PASS\n";
        std::cout << "All Scheduler Integration tests passed.\n";

    } catch (const std::exception& exception) {
        std::cerr << "TEST FAILED: " << exception.what() << '\n';
        return 1;
    }

    return 0;
}
