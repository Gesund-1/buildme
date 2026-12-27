#ifndef NANOMIND_SCHEDULER_H
#define NANOMIND_SCHEDULER_H

#include <cstddef>

namespace nm {
namespace training {

enum class SchedulerType {
    Constant,
    Step,
    Exponential,
    Cosine,
    Warmup
};

struct SchedulerConfig {
    SchedulerType type = SchedulerType::Constant;

    float initial_learning_rate = 0.001f;
    float minimum_learning_rate = 0.0f;
    float decay_factor = 0.1f;

    size_t step_size = 100;
    size_t total_steps = 1000;
    size_t warmup_steps = 100;
};

class LearningRateScheduler {
public:
    explicit LearningRateScheduler(
        const SchedulerConfig& config = SchedulerConfig()
    );

    float learning_rate(size_t step) const;

    const SchedulerConfig& config() const;

private:
    SchedulerConfig config_;
};

}
}

#endif
