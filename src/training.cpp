#include "training.h"

#include <cmath>
#include <exception>
#include <limits>
#include <stdexcept>

namespace nm {
namespace training {

TrainingEngine::TrainingEngine(const TrainingConfig& config)
    : optimizer_(
        config.learning_rate,
        config.beta1,
        config.beta2,
        config.epsilon,
        config.weight_decay
    ),
      scheduler_(nullptr),
      max_gradient_norm_(config.max_gradient_norm),
      last_gradient_norm_(0.0f),
      last_gradient_clipped_(false) {

    if (!std::isfinite(max_gradient_norm_) ||
        max_gradient_norm_ < 0.0f) {
        throw std::invalid_argument(
            "Invalid maximum gradient norm"
        );
    }
}

void TrainingEngine::add_parameter(
    autograd::Variable& parameter
) {
    if (!parameter.requires_grad()) {
        throw std::invalid_argument(
            "Training parameter must require gradients"
        );
    }

    for (autograd::Variable* existing : parameters_) {
        if (existing == &parameter) return;
    }

    parameters_.push_back(&parameter);
}

void TrainingEngine::clear_parameters() {
    parameters_.clear();
}

void TrainingEngine::zero_grad() {
    optimizer_.zero_grad(parameters_);
}

void TrainingEngine::set_scheduler(
    const SchedulerConfig& config
) {
    std::unique_ptr<LearningRateScheduler> next_scheduler(
        new LearningRateScheduler(config)
    );

    scheduler_ = std::move(next_scheduler);
}

void TrainingEngine::clear_scheduler() {
    scheduler_.reset();
}

float TrainingEngine::current_learning_rate() const {
    return optimizer_.learning_rate();
}

bool TrainingEngine::update_learning_rate(std::string* error) {
    if (!scheduler_) {
        return true;
    }

    try {
        const float rate = scheduler_->learning_rate(steps());

        if (!std::isfinite(rate) || rate <= 0.0f) {
            if (error) {
                *error = "Scheduler produced an invalid learning rate";
            }
            return false;
        }

        optimizer_.set_learning_rate(rate);
        return true;

    } catch (const std::exception& exception) {
        if (error) *error = exception.what();
        return false;
    }
}

bool TrainingEngine::clip_gradients(std::string* error) {
    double squared_norm = 0.0;

    for (autograd::Variable* parameter : parameters_) {
        const nm::Tensor& gradient = parameter->grad();

        for (size_t i = 0; i < gradient.numel(); ++i) {
            const double value = gradient.at(i);

            if (!std::isfinite(value)) {
                if (error) {
                    *error = "Non-finite gradient detected";
                }
                return false;
            }

            squared_norm += value * value;
        }
    }

    const double norm = std::sqrt(squared_norm);

    if (!std::isfinite(norm) ||
        norm > static_cast<double>(
            std::numeric_limits<float>::max()
        )) {
        if (error) {
            *error = "Gradient norm is invalid";
        }
        return false;
    }

    last_gradient_norm_ = static_cast<float>(norm);
    last_gradient_clipped_ = false;

    if (max_gradient_norm_ <= 0.0f ||
        norm <= static_cast<double>(max_gradient_norm_)) {
        return true;
    }

    const double scale =
        static_cast<double>(max_gradient_norm_) / norm;

    for (autograd::Variable* parameter : parameters_) {
        nm::Tensor& gradient = parameter->mutable_grad();

        for (size_t i = 0; i < gradient.numel(); ++i) {
            gradient.at(i) = static_cast<float>(
                static_cast<double>(gradient.at(i)) * scale
            );
        }
    }

    last_gradient_clipped_ = true;
    return true;
}

bool TrainingEngine::train_loss(
    autograd::Variable& loss,
    float* loss_value,
    std::string* error
) {
    if (parameters_.empty()) {
        if (error) *error = "No trainable parameters";
        return false;
    }

    if (!loss.requires_grad()) {
        if (error) *error = "Loss does not require gradients";
        return false;
    }

    if (loss.data().numel() != 1) {
        if (error) *error = "Loss must be scalar";
        return false;
    }

    const float current_loss = loss.data().at(0);

    if (!std::isfinite(current_loss)) {
        if (error) *error = "Loss is not finite";
        return false;
    }

    try {
        zero_grad();

        loss.backward();

        if (!clip_gradients(error)) {
            zero_grad();
            return false;
        }

        if (!update_learning_rate(error)) {
            zero_grad();
            return false;
        }

        optimizer_.step(parameters_);

        if (loss_value) {
            *loss_value = current_loss;
        }

        return true;

    } catch (const std::exception& exception) {
        zero_grad();

        if (error) *error = exception.what();

        return false;
    }
}

bool TrainingEngine::train_batch(
    const std::vector<autograd::Variable*>& losses,
    TrainingResult* result,
    std::string* error
) {
    if (parameters_.empty()) {
        if (error) *error = "No trainable parameters";
        return false;
    }

    if (losses.empty()) {
        if (error) *error = "Batch must contain at least one loss";
        return false;
    }

    double total_loss = 0.0;

    for (const autograd::Variable* loss : losses) {
        if (!loss) {
            if (error) *error = "Batch contains a null loss";
            return false;
        }

        if (!loss->requires_grad()) {
            if (error) *error = "Loss does not require gradients";
            return false;
        }

        if (loss->data().numel() != 1) {
            if (error) *error = "Every batch loss must be scalar";
            return false;
        }

        const float value = loss->data().at(0);

        if (!std::isfinite(value)) {
            if (error) *error = "Batch contains a non-finite loss";
            return false;
        }

        total_loss += static_cast<double>(value);
    }

    const double average_loss =
        total_loss / static_cast<double>(losses.size());

    if (!std::isfinite(average_loss)) {
        if (error) *error = "Average loss is not finite";
        return false;
    }

    const float gradient_scale =
        1.0f / static_cast<float>(losses.size());

    try {
        zero_grad();

        for (autograd::Variable* loss : losses) {
            loss->backward_accumulate(gradient_scale);
        }

        if (!clip_gradients(error)) {
            zero_grad();
            return false;
        }

        if (!update_learning_rate(error)) {
            zero_grad();
            return false;
        }

        optimizer_.step(parameters_);

        if (result) {
            result->steps = steps();
            result->samples = losses.size();
            result->total_loss = static_cast<float>(total_loss);
            result->average_loss = static_cast<float>(average_loss);
            result->gradient_norm = last_gradient_norm_;
            result->gradient_clipped = last_gradient_clipped_;
            result->learning_rate = current_learning_rate();
        }

        return true;

    } catch (const std::exception& exception) {
        zero_grad();

        if (error) *error = exception.what();

        return false;
    }
}

size_t TrainingEngine::steps() const {
    return optimizer_.steps();
}

size_t TrainingEngine::parameter_count() const {
    return parameters_.size();
}

float TrainingEngine::gradient_norm() const {
    return last_gradient_norm_;
}

bool TrainingEngine::gradient_clipped() const {
    return last_gradient_clipped_;
}

}
}
