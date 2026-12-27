#include "scheduler.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace nm {
namespace training {

LearningRateScheduler::LearningRateScheduler(
    const SchedulerConfig& config
)
    : config_(config) {

    if (!std::isfinite(config_.initial_learning_rate) ||
        config_.initial_learning_rate <= 0.0f) {
        throw std::invalid_argument(
            "Initial learning rate must be finite and positive"
        );
    }

    if (!std::isfinite(config_.minimum_learning_rate) ||
        config_.minimum_learning_rate < 0.0f ||
        config_.minimum_learning_rate > config_.initial_learning_rate) {
        throw std::invalid_argument(
            "Invalid minimum learning rate"
        );
    }

    if (!std::isfinite(config_.decay_factor) ||
        config_.decay_factor <= 0.0f ||
        config_.decay_factor > 1.0f) {
        throw std::invalid_argument(
            "Decay factor must be in range (0, 1]"
        );
    }

    switch (config_.type) {
        case SchedulerType::Constant:
            break;

        case SchedulerType::Step:
            if (config_.step_size == 0)
                throw std::invalid_argument("Step size must be positive");
            break;

        case SchedulerType::Exponential:
            break;

        case SchedulerType::Cosine:
            if (config_.total_steps == 0)
                throw std::invalid_argument("Total steps must be positive");
            break;

        case SchedulerType::Warmup:
            if (config_.warmup_steps == 0)
                throw std::invalid_argument("Warmup steps must be positive");
            break;

        default:
            throw std::invalid_argument("Unknown scheduler type");
    }
}

float LearningRateScheduler::learning_rate(size_t step) const {
    const float initial = config_.initial_learning_rate;
    const float minimum = config_.minimum_learning_rate;

    double result = initial;

    switch (config_.type) {
        case SchedulerType::Constant:
            result = initial;
            break;

        case SchedulerType::Step: {
            const size_t decay_steps = step / config_.step_size;
            result = static_cast<double>(initial) *
                std::pow(
                    static_cast<double>(config_.decay_factor),
                    static_cast<double>(decay_steps)
                );
            break;
        }

        case SchedulerType::Exponential:
            result = static_cast<double>(initial) *
                std::pow(
                    static_cast<double>(config_.decay_factor),
                    static_cast<double>(step)
                );
            break;

        case SchedulerType::Cosine: {
            const size_t bounded_step =
                std::min(step, config_.total_steps);

            const double progress =
                static_cast<double>(bounded_step) /
                static_cast<double>(config_.total_steps);

            const double cosine =
                0.5 * (1.0 + std::cos(3.14159265358979323846 * progress));

            result = minimum +
                (initial - minimum) * cosine;
            break;
        }

        case SchedulerType::Warmup: {
            if (step < config_.warmup_steps) {
                const double progress =
                    static_cast<double>(step + 1) /
                    static_cast<double>(config_.warmup_steps);

                result = minimum +
                    (initial - minimum) * progress;
            } else {
                result = initial;
            }
            break;
        }
    }

    result = std::max(
        static_cast<double>(minimum),
        result
    );

    return static_cast<float>(result);
}

const SchedulerConfig& LearningRateScheduler::config() const {
    return config_;
}

}
}
