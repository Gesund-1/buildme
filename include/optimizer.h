#ifndef NANOMIND_OPTIMIZER_H
#define NANOMIND_OPTIMIZER_H

#include "autograd.h"

#include <cstddef>
#include <vector>

namespace nm {
namespace autograd {

class Adam {
public:
    explicit Adam(
        float learning_rate = 0.001f,
        float beta1 = 0.9f,
        float beta2 = 0.999f,
        float epsilon = 1e-8f,
        float weight_decay = 0.0f
    );

    void step(const std::vector<Variable*>& parameters);
    void zero_grad(const std::vector<Variable*>& parameters);

    size_t steps() const;
    void set_learning_rate(float learning_rate);
    float learning_rate() const;

private:
    struct State {
        Tensor first_moment;
        Tensor second_moment;

        explicit State(const Tensor& value);
    };

    float learning_rate_;
    float beta1_;
    float beta2_;
    float epsilon_;
    float weight_decay_;

    size_t steps_;
    std::vector<State> states_;
};

}
}

#endif
