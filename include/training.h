#ifndef NANOMIND_TRAINING_H
#define NANOMIND_TRAINING_H

#include "autograd.h"
#include "optimizer.h"
#include "scheduler.h"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace nm {
namespace training {

struct TrainingConfig {
    float learning_rate = 0.001f;
    float beta1 = 0.9f;
    float beta2 = 0.999f;
    float epsilon = 1e-8f;
    float weight_decay = 0.0f;

    // 0 disables gradient clipping.
    float max_gradient_norm = 1.0f;
};

struct TrainingResult {
    size_t steps = 0;
    size_t samples = 0;
    float total_loss = 0.0f;
    float average_loss = 0.0f;
    float gradient_norm = 0.0f;
    bool gradient_clipped = false;
    float learning_rate = 0.0f;
};

class TrainingEngine {
public:
    explicit TrainingEngine(
        const TrainingConfig& config = TrainingConfig()
    );

    void add_parameter(autograd::Variable& parameter);
    void clear_parameters();
    void zero_grad();

    void set_scheduler(const SchedulerConfig& config);
    void clear_scheduler();

    float current_learning_rate() const;

    bool train_loss(
        autograd::Variable& loss,
        float* loss_value = nullptr,
        std::string* error = nullptr
    );

    bool train_batch(
        const std::vector<autograd::Variable*>& losses,
        TrainingResult* result = nullptr,
        std::string* error = nullptr
    );

    size_t steps() const;
    size_t parameter_count() const;

    float gradient_norm() const;
    bool gradient_clipped() const;

private:
    autograd::Adam optimizer_;
    std::vector<autograd::Variable*> parameters_;

    std::unique_ptr<LearningRateScheduler> scheduler_;

    float max_gradient_norm_;
    float last_gradient_norm_;
    bool last_gradient_clipped_;

    bool update_learning_rate(std::string* error);
    bool clip_gradients(std::string* error);
};

}
}

#endif
