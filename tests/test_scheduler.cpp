#include "scheduler.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace nm::training;

namespace {

void check(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

void near(float actual, float expected, float tolerance, const char* message) {
    if (std::fabs(actual - expected) > tolerance)
        throw std::runtime_error(message);
}

void test_constant() {
    SchedulerConfig config;
    config.type = SchedulerType::Constant;
    config.initial_learning_rate = 0.01f;

    LearningRateScheduler scheduler(config);

    near(scheduler.learning_rate(0), 0.01f, 1e-7f, "Constant step 0");
    near(scheduler.learning_rate(100), 0.01f, 1e-7f, "Constant step 100");
}

void test_step() {
    SchedulerConfig config;
    config.type = SchedulerType::Step;
    config.initial_learning_rate = 0.01f;
    config.decay_factor = 0.5f;
    config.step_size = 10;

    LearningRateScheduler scheduler(config);

    near(scheduler.learning_rate(0), 0.01f, 1e-7f, "Step 0");
    near(scheduler.learning_rate(9), 0.01f, 1e-7f, "Step 9");
    near(scheduler.learning_rate(10), 0.005f, 1e-7f, "Step 10");
    near(scheduler.learning_rate(20), 0.0025f, 1e-7f, "Step 20");
}

void test_exponential() {
    SchedulerConfig config;
    config.type = SchedulerType::Exponential;
    config.initial_learning_rate = 0.01f;
    config.decay_factor = 0.5f;

    LearningRateScheduler scheduler(config);

    near(scheduler.learning_rate(0), 0.01f, 1e-7f, "Exponential 0");
    near(scheduler.learning_rate(1), 0.005f, 1e-7f, "Exponential 1");
    near(scheduler.learning_rate(2), 0.0025f, 1e-7f, "Exponential 2");
}

void test_cosine() {
    SchedulerConfig config;
    config.type = SchedulerType::Cosine;
    config.initial_learning_rate = 0.01f;
    config.minimum_learning_rate = 0.001f;
    config.total_steps = 100;

    LearningRateScheduler scheduler(config);

    near(scheduler.learning_rate(0), 0.01f, 1e-7f, "Cosine start");
    near(scheduler.learning_rate(50), 0.0055f, 1e-6f, "Cosine midpoint");
    near(scheduler.learning_rate(100), 0.001f, 1e-7f, "Cosine end");
    near(scheduler.learning_rate(200), 0.001f, 1e-7f, "Cosine clamp");
}

void test_warmup() {
    SchedulerConfig config;
    config.type = SchedulerType::Warmup;
    config.initial_learning_rate = 0.01f;
    config.minimum_learning_rate = 0.002f;
    config.warmup_steps = 4;

    LearningRateScheduler scheduler(config);

    near(scheduler.learning_rate(0), 0.004f, 1e-7f, "Warmup step 0");
    near(scheduler.learning_rate(1), 0.006f, 1e-7f, "Warmup step 1");
    near(scheduler.learning_rate(2), 0.008f, 1e-7f, "Warmup step 2");
    near(scheduler.learning_rate(3), 0.01f, 1e-7f, "Warmup end");
    near(scheduler.learning_rate(4), 0.01f, 1e-7f, "Warmup complete");
}

void test_invalid_config() {
    SchedulerConfig config;
    config.type = SchedulerType::Step;
    config.step_size = 0;

    bool rejected = false;

    try {
        LearningRateScheduler scheduler(config);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }

    check(rejected, "Invalid step size must be rejected");

    config = SchedulerConfig();
    config.initial_learning_rate = -0.1f;

    rejected = false;

    try {
        LearningRateScheduler scheduler(config);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }

    check(rejected, "Negative learning rate must be rejected");
}

}

int main() {
    try {
        test_constant();
        test_step();
        test_exponential();
        test_cosine();
        test_warmup();
        test_invalid_config();

        std::cout << "Constant scheduler: PASS\n";
        std::cout << "Step scheduler: PASS\n";
        std::cout << "Exponential scheduler: PASS\n";
        std::cout << "Cosine scheduler: PASS\n";
        std::cout << "Warmup scheduler: PASS\n";
        std::cout << "Invalid configuration: PASS\n";
        std::cout << "All Scheduler tests passed.\n";

        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Scheduler test failed: " << error.what() << '\n';
        return 1;
    }
}
