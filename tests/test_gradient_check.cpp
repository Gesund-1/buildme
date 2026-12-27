#include "autograd.h"

#include <cmath>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace nm;
using namespace nm::autograd;

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

float numerical_gradient(
    const Tensor& original,
    size_t index,
    const std::function<float(const Tensor&)>& evaluate
) {
    const float epsilon = 0.001f;

    Tensor plus = original;
    Tensor minus = original;

    plus.at(index) += epsilon;
    minus.at(index) -= epsilon;

    return (evaluate(plus) - evaluate(minus))
        / (2.0f * epsilon);
}

float tensor_mean(const Tensor& value) {
    float sum = 0.0f;
    for (float x : value.data()) sum += x;
    return sum / static_cast<float>(value.numel());
}

float tensor_mse(const Tensor& value) {
    return tensor_mean(multiply(value, value));
}

void compare_gradient(
    float automatic,
    float numerical,
    const std::string& name
) {
    const float tolerance = 0.005f;

    if (std::fabs(automatic - numerical) > tolerance) {
        std::cerr
            << name
            << " automatic=" << automatic
            << " numerical=" << numerical
            << std::endl;

        throw std::runtime_error("Gradient check failed");
    }
}

int main() {
    try {
        // Test 1: Add
        {
            Variable a(Tensor({2}, {1.5f, 2.5f}));
            Variable b(Tensor({2}, {3.0f, 4.0f}));

            Variable sum = add(a, b);
            Variable loss = mean(multiply(sum, sum));
            loss.backward();

            for (size_t i = 0; i < 2; ++i) {
                float numerical = numerical_gradient(
                    a.data(), i,
                    [&](const Tensor& value) {
                        return tensor_mse(add(value, b.data()));
                    }
                );

                compare_gradient(
                    a.grad().at(i), numerical, "Add"
                );
            }
        }

        // Test 2: Multiply
        {
            Variable a(Tensor({2}, {1.5f, 2.5f}));
            Variable b(Tensor({2}, {3.0f, 4.0f}));

            Variable loss = mean(multiply(a, b));
            loss.backward();

            for (size_t i = 0; i < 2; ++i) {
                float numerical = numerical_gradient(
                    a.data(), i,
                    [&](const Tensor& value) {
                        return tensor_mean(multiply(value, b.data()));
                    }
                );

                compare_gradient(
                    a.grad().at(i), numerical, "Multiply"
                );
            }
        }

        // Test 3: Matmul
        {
            Variable a(Tensor(
                {2, 2}, {1.0f, 2.0f, 3.0f, 4.0f}
            ));

            Variable b(Tensor(
                {2, 2}, {2.0f, 1.0f, 0.5f, 3.0f}
            ));

            Variable loss = mean(matmul(a, b));
            loss.backward();

            for (size_t i = 0; i < 4; ++i) {
                float numerical = numerical_gradient(
                    a.data(), i,
                    [&](const Tensor& value) {
                        return tensor_mean(nm::matmul(value, b.data()));
                    }
                );

                compare_gradient(
                    a.grad().at(i), numerical, "Matmul"
                );
            }
        }

        // Test 4: Linear weight
        {
            Variable input(Tensor(
                {2, 2}, {1.0f, 2.0f, 3.0f, 4.0f}
            ), false);

            Variable weight(Tensor(
                {2, 2}, {0.5f, 1.0f, 1.5f, 2.0f}
            ));

            Variable bias(Tensor({2}, 0.1f));

            Variable output = linear(input, weight, bias);
            Variable loss = mean(multiply(output, output));
            loss.backward();

            for (size_t i = 0; i < 4; ++i) {
                float numerical = numerical_gradient(
                    weight.data(), i,
                    [&](const Tensor& value) {
                        Tensor result = nm::add(
                            nm::matmul(input.data(), value),
                            Tensor({2, 2}, 0.1f)
                        );

                        return tensor_mse(result);
                    }
                );

                compare_gradient(
                    weight.grad().at(i), numerical, "Linear weight"
                );
            }
        }

        // Test 5: Cross entropy
        {
            Variable logits(Tensor(
                {3}, {2.0f, 1.0f, 0.5f}
            ));

            Variable loss = cross_entropy(logits, 0);
            loss.backward();

            for (size_t i = 0; i < 3; ++i) {
                float numerical = numerical_gradient(
                    logits.data(), i,
                    [&](const Tensor& value) {
                        Variable temporary(value, false);
                        return cross_entropy(temporary, 0)
                            .data().at(0);
                    }
                );

                compare_gradient(
                    logits.grad().at(i), numerical,
                    "Cross entropy"
                );
            }
        }

        std::cout << "All gradient checks passed." << std::endl;

    } catch (const std::exception& error) {
        std::cerr
            << "GRADIENT CHECK FAILED: "
            << error.what() << std::endl;
        return 1;
    }

    return 0;
}
