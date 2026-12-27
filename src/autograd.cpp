#include "autograd.h"

#include <algorithm>
#include <cmath>
#include <cmath>
#include <functional>
#include <stdexcept>
#include <unordered_set>
#include <vector>

namespace nm {
namespace autograd {

struct Node {
    Tensor value;
    Tensor gradient;
    bool requires_grad;

    std::vector<std::shared_ptr<Node>> parents;
    std::function<void()> backward_fn;

    Node(const Tensor& input, bool trainable)
        : value(input),
          gradient(input.shape(), 0.0f),
          requires_grad(trainable) {}
};

namespace {

void accumulate(
    const std::shared_ptr<Node>& node,
    const Tensor& gradient
) {
    if (!node || !node->requires_grad) {
        return;
    }

    if (node->gradient.shape() != gradient.shape()) {
        throw std::runtime_error("Gradient shape mismatch");
    }

    for (size_t i = 0; i < gradient.numel(); ++i) {
        node->gradient.at(i) += gradient.at(i);
    }
}


} // namespace

Variable::Variable(
    const Tensor& value,
    bool requires_grad
) : node_(std::make_shared<Node>(value, requires_grad)) {}

Variable::Variable(const std::shared_ptr<Node>& node)
    : node_(node) {}

const Tensor& Variable::data() const {
    return node_->value;
}

Tensor& Variable::mutable_data() {
    return node_->value;
}

const Tensor& Variable::grad() const {



    return node_->gradient;



}



Tensor& Variable::mutable_grad() {
    return node_->gradient;
}

bool Variable::requires_grad() const {
    return node_->requires_grad;
}

void Variable::zero_grad() {
    node_->gradient.fill(0.0f);
}

void Variable::backward() {
    if (!node_->requires_grad) throw std::runtime_error("Cannot backward through non-trainable variable");
    if (node_->value.numel() != 1) throw std::runtime_error("Backward requires a scalar output");
    std::vector<std::shared_ptr<Node>> graph;
    std::unordered_set<Node*> visited;
    std::function<void(const std::shared_ptr<Node>&)> visit = [&](const std::shared_ptr<Node>& current) {
        if (!current || !visited.insert(current.get()).second) return;
        for (const auto& parent : current->parents) visit(parent);
        graph.push_back(current);
    };
    visit(node_);
    for (const auto& current : graph) current->gradient.fill(0.0f);
    node_->gradient.fill(1.0f);
    for (auto it = graph.rbegin(); it != graph.rend(); ++it) {
        if ((*it)->backward_fn) (*it)->backward_fn();
    }
}

void Variable::backward_accumulate(float gradient) {
    if (!std::isfinite(gradient)) throw std::invalid_argument("Gradient seed must be finite");
    if (!node_->requires_grad) throw std::runtime_error("Cannot backward through non-trainable variable");
    if (node_->value.numel() != 1) throw std::runtime_error("Backward requires a scalar output");
    std::vector<std::shared_ptr<Node>> graph;
    std::unordered_set<Node*> visited;
    std::function<void(const std::shared_ptr<Node>&)> visit = [&](const std::shared_ptr<Node>& current) {
        if (!current || !visited.insert(current.get()).second) return;
        for (const auto& parent : current->parents) visit(parent);
        graph.push_back(current);
    };
    visit(node_);
    node_->gradient.at(0) += gradient;
    for (auto it = graph.rbegin(); it != graph.rend(); ++it) {
        if ((*it)->backward_fn) (*it)->backward_fn();
    }
}


Variable add(
    const Variable& a,
    const Variable& b
) {
    Tensor result = nm::add(a.node_->value, b.node_->value);

    bool trainable =
        a.node_->requires_grad || b.node_->requires_grad;

    auto output = std::make_shared<Node>(result, trainable);

    output->parents = {a.node_, b.node_};

    output->backward_fn = [output, left = a.node_, right = b.node_]() {
        if (left->requires_grad) {
            accumulate(left, output->gradient);
        }

        if (right->requires_grad) {
            accumulate(right, output->gradient);
        }
    };

    return Variable(output);
}

Variable multiply(
    const Variable& a,
    const Variable& b
) {
    Tensor result = nm::multiply(a.node_->value, b.node_->value);

    bool trainable =
        a.node_->requires_grad || b.node_->requires_grad;

    auto output = std::make_shared<Node>(result, trainable);

    output->parents = {a.node_, b.node_};

    output->backward_fn = [output, left = a.node_, right = b.node_]() {
        if (left->requires_grad) {
            Tensor gradient(left->value.shape());

            for (size_t i = 0; i < gradient.numel(); ++i) {
                gradient.at(i) =
                    output->gradient.at(i) * right->value.at(i);
            }

            accumulate(left, gradient);
        }

        if (right->requires_grad) {
            Tensor gradient(right->value.shape());

            for (size_t i = 0; i < gradient.numel(); ++i) {
                gradient.at(i) =
                    output->gradient.at(i) * left->value.at(i);
            }

            accumulate(right, gradient);
        }
    };

    return Variable(output);
}

Variable matmul(
    const Variable& a,
    const Variable& b
) {
    Tensor result = nm::matmul(a.node_->value, b.node_->value);

    bool trainable =
        a.node_->requires_grad || b.node_->requires_grad;

    auto output = std::make_shared<Node>(result, trainable);

    output->parents = {a.node_, b.node_};

    output->backward_fn = [output, left = a.node_, right = b.node_]() {
        if (left->requires_grad) {
            Tensor gradient = nm::matmul(
                output->gradient,
                nm::transpose(right->value)
            );

            accumulate(left, gradient);
        }

        if (right->requires_grad) {
            Tensor gradient = nm::matmul(
                nm::transpose(left->value),
                output->gradient
            );

            accumulate(right, gradient);
        }
    };

    return Variable(output);
}

Variable mean(const Variable& input) {
    const Tensor& source = input.node_->value;

    double total = 0.0;

    for (size_t i = 0; i < source.numel(); ++i) {
        total += source.at(i);
    }

    Tensor result({1}, static_cast<float>(
        total / static_cast<double>(source.numel())
    ));

    auto output = std::make_shared<Node>(
        result,
        input.node_->requires_grad
    );

    output->parents = {input.node_};

    output->backward_fn = [output, parent = input.node_]() {
        if (!parent->requires_grad) {
            return;
        }

        Tensor gradient(parent->value.shape());

        const float scale =
            output->gradient.at(0) /
            static_cast<float>(parent->value.numel());

        for (size_t i = 0; i < gradient.numel(); ++i) {
            gradient.at(i) = scale;
        }

        accumulate(parent, gradient);
    };

    return Variable(output);
}

Variable linear(
    const Variable& input,
    const Variable& weight,
    const Variable& bias
) {
    const Tensor& x = input.node_->value;
    const Tensor& w = weight.node_->value;
    const Tensor& b = bias.node_->value;

    if (x.ndim() != 2 || w.ndim() != 2 || b.ndim() != 1)
        throw std::invalid_argument("Invalid Linear dimensions");

    if (x.shape()[1] != w.shape()[0] ||
        w.shape()[1] != b.numel())
        throw std::invalid_argument("Linear shape mismatch");

    Tensor result = nm::matmul(x, w);

    for (size_t i = 0; i < result.shape()[0]; ++i)
        for (size_t j = 0; j < result.shape()[1]; ++j)
            result.at2d(i, j) += b.at(j);

    bool trainable = input.node_->requires_grad ||
                     weight.node_->requires_grad ||
                     bias.node_->requires_grad;

    auto output = std::make_shared<Node>(result, trainable);
    output->parents = {input.node_, weight.node_, bias.node_};

    output->backward_fn = [
        output,
        xnode = input.node_,
        wnode = weight.node_,
        bnode = bias.node_
    ]() {
        const Tensor& grad = output->gradient;

        if (xnode->requires_grad)
            accumulate(xnode, nm::matmul(
                grad, nm::transpose(wnode->value)));

        if (wnode->requires_grad)
            accumulate(wnode, nm::matmul(
                nm::transpose(xnode->value), grad));

        if (bnode->requires_grad) {
            Tensor db(bnode->value.shape(), 0.0f);

            for (size_t i = 0; i < grad.shape()[0]; ++i)
                for (size_t j = 0; j < grad.shape()[1]; ++j)
                    db.at(j) += grad.at2d(i, j);

            accumulate(bnode, db);
        }
    };

    return Variable(output);
}

} // namespace autograd
} // namespace nm

namespace nm {
namespace autograd {

Variable cross_entropy(const Variable& logits, size_t target_index) {
    const Tensor& source = logits.node_->value;

    if (source.ndim() != 1) {
        throw std::invalid_argument("Cross entropy expects 1D logits");
    }

    if (target_index >= source.numel()) {
        throw std::out_of_range("Cross entropy target index out of range");
    }

    float maximum = source.at(0);

    for (size_t i = 0; i < source.numel(); ++i) {
        float value = source.at(i);

        if (!std::isfinite(value)) {
            throw std::invalid_argument("Cross entropy logits must be finite");
        }

        maximum = std::max(maximum, value);
    }

    double exponential_sum = 0.0;

    for (size_t i = 0; i < source.numel(); ++i) {
        exponential_sum += std::exp(
            static_cast<double>(source.at(i) - maximum)
        );
    }

    if (!(exponential_sum > 0.0) || !std::isfinite(exponential_sum)) {
        throw std::runtime_error("Invalid cross entropy exponential sum");
    }

    double log_sum = static_cast<double>(maximum) +
                     std::log(exponential_sum);

    Tensor result({1}, static_cast<float>(
        log_sum - source.at(target_index)
    ));

    auto output = std::make_shared<Node>(
        result,
        logits.node_->requires_grad
    );

    output->parents = {logits.node_};

    output->backward_fn = [
        output,
        parent = logits.node_,
        target_index,
        maximum,
        exponential_sum
    ]() {
        if (!parent->requires_grad) return;

        Tensor gradient(parent->value.shape());

        for (size_t i = 0; i < parent->value.numel(); ++i) {
            double probability =
                std::exp(static_cast<double>(
                    parent->value.at(i) - maximum
                )) / exponential_sum;

            gradient.at(i) = static_cast<float>(
                probability - (i == target_index ? 1.0 : 0.0)
            );

            gradient.at(i) *= output->gradient.at(0);
        }

        accumulate(parent, gradient);
    };

    return Variable(output);
}

}
}
