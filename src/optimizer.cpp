#include "optimizer.h"

#include <cmath>
#include <stdexcept>

namespace nm {
namespace autograd {

Adam::State::State(const Tensor& value)
    : first_moment(value.shape(), 0.0f),
      second_moment(value.shape(), 0.0f) {}

Adam::Adam(
    float learning_rate,
    float beta1,
    float beta2,
    float epsilon,
    float weight_decay
)
    : learning_rate_(learning_rate),
      beta1_(beta1),
      beta2_(beta2),
      epsilon_(epsilon),
      weight_decay_(weight_decay),
      steps_(0) {

    if (!std::isfinite(learning_rate_) || learning_rate_ <= 0.0f)
        throw std::invalid_argument("Invalid Adam learning rate");

    if (!std::isfinite(beta1_) || beta1_ < 0.0f || beta1_ >= 1.0f)
        throw std::invalid_argument("Invalid Adam beta1");

    if (!std::isfinite(beta2_) || beta2_ < 0.0f || beta2_ >= 1.0f)
        throw std::invalid_argument("Invalid Adam beta2");

    if (!std::isfinite(epsilon_) || epsilon_ <= 0.0f)
        throw std::invalid_argument("Invalid Adam epsilon");

    if (!std::isfinite(weight_decay_) || weight_decay_ < 0.0f)
        throw std::invalid_argument("Invalid Adam weight decay");
}

void Adam::step(const std::vector<Variable*>& parameters) {
    if (parameters.empty()) return;

    if (steps_ == static_cast<size_t>(-1))
        throw std::overflow_error("Adam step counter overflow");

    if (states_.empty()) {
        states_.reserve(parameters.size());

        for (Variable* parameter : parameters) {
            if (!parameter)
                throw std::invalid_argument("Null Adam parameter");

            states_.emplace_back(parameter->data());
        }
    }

    if (states_.size() != parameters.size())
        throw std::invalid_argument("Adam parameter count changed");

    // Validate before modifying any parameter.
    for (size_t p = 0; p < parameters.size(); ++p) {
        Variable* parameter = parameters[p];

        if (!parameter)
            throw std::invalid_argument("Null Adam parameter");

        const Tensor& value = parameter->data();
        const Tensor& gradient = parameter->grad();

        if (value.shape() != gradient.shape() ||
            value.shape() != states_[p].first_moment.shape()) {
            throw std::invalid_argument("Adam tensor shape mismatch");
        }

        for (size_t i = 0; i < value.numel(); ++i) {
            if (!std::isfinite(value.at(i)) ||
                !std::isfinite(gradient.at(i))) {
                throw std::invalid_argument(
                    "Adam parameter or gradient is not finite"
                );
            }
        }
    }

    const size_t next_step = steps_ + 1;

    const double correction1 =
        1.0 - std::pow(static_cast<double>(beta1_),
                       static_cast<double>(next_step));

    const double correction2 =
        1.0 - std::pow(static_cast<double>(beta2_),
                       static_cast<double>(next_step));

    for (size_t p = 0; p < parameters.size(); ++p) {
        Variable* parameter = parameters[p];

        if (!parameter->requires_grad())
            continue;

        Tensor& value = parameter->mutable_data();
        const Tensor& gradient = parameter->grad();

        State& state = states_[p];

        for (size_t i = 0; i < value.numel(); ++i) {
            const double g =
                static_cast<double>(gradient.at(i)) +
                static_cast<double>(weight_decay_) * value.at(i);

            const double m =
                beta1_ * state.first_moment.at(i) +
                (1.0 - beta1_) * g;

            const double v =
                beta2_ * state.second_moment.at(i) +
                (1.0 - beta2_) * g * g;

            state.first_moment.at(i) = static_cast<float>(m);
            state.second_moment.at(i) = static_cast<float>(v);

            const double m_hat = m / correction1;
            const double v_hat = v / correction2;

            const double update =
                learning_rate_ * m_hat /
                (std::sqrt(v_hat) + epsilon_);

            value.at(i) = static_cast<float>(
                static_cast<double>(value.at(i)) - update
            );
        }
    }

    steps_ = next_step;
}

void Adam::zero_grad(const std::vector<Variable*>& parameters) {
    for (Variable* parameter : parameters) {
        if (!parameter)
            throw std::invalid_argument("Null Adam parameter");

        parameter->zero_grad();
    }
}

size_t Adam::steps() const {
    return steps_;
}

void Adam::set_learning_rate(float learning_rate) {
    if (!std::isfinite(learning_rate) || learning_rate <= 0.0f)
        throw std::invalid_argument("Adam learning rate must be finite and positive");
    learning_rate_ = learning_rate;
}

float Adam::learning_rate() const {
    return learning_rate_;
}

}
}
