#ifndef NANOMIND_AUTOGRAD_H
#define NANOMIND_AUTOGRAD_H

#include "tensor.h"

#include <memory>
#include <cstddef>

namespace nm {
namespace autograd {

struct Node;

class Variable {
public:
    explicit Variable(
        const Tensor& value,
        bool requires_grad = true
    );

    const Tensor& data() const;
    Tensor& mutable_data();
    const Tensor& grad() const;
    Tensor& mutable_grad();

    bool requires_grad() const;

    void zero_grad();
    void backward();
    void backward_accumulate(float gradient = 1.0f);

private:
    explicit Variable(const std::shared_ptr<Node>& node);

    std::shared_ptr<Node> node_;

    friend Variable add(const Variable&, const Variable&);
    friend Variable multiply(const Variable&, const Variable&);
    friend Variable matmul(const Variable&, const Variable&);
    friend Variable mean(const Variable&);

    friend Variable cross_entropy(const Variable&, size_t);
    friend Variable linear(const Variable&, const Variable&, const Variable&);
};

Variable add(const Variable& a, const Variable& b);

Variable multiply(
    const Variable& a,
    const Variable& b
);

Variable matmul(
    const Variable& a,
    const Variable& b
);

Variable mean(const Variable& input);

Variable linear(
    const Variable& input,
    const Variable& weight,
    const Variable& bias
);

Variable cross_entropy(
    const Variable& logits,
    size_t target_index
);

} // namespace autograd
} // namespace nm

#endif
