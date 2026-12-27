#ifndef NANOMIND_TENSOR_H
#define NANOMIND_TENSOR_H

#include <cstddef>
#include <vector>
#include <initializer_list>

namespace nm {

class Tensor {
public:
    Tensor(
        const std::vector<size_t>& shape,
        float initial_value = 0.0f
    );

    Tensor(
        const std::vector<size_t>& shape,
        const std::vector<float>& values
    );

    Tensor(const Tensor& other);
    Tensor(Tensor&& other) noexcept;

    Tensor& operator=(const Tensor& other);
    Tensor& operator=(Tensor&& other) noexcept;

    ~Tensor();

    const std::vector<size_t>& shape() const;
    const std::vector<float>& data() const;
    float* mutable_data();

    size_t ndim() const;
    size_t numel() const;

    float& at(size_t index);
    float at(size_t index) const;

    float& at2d(size_t row, size_t col);
    float at2d(size_t row, size_t col) const;

    void fill(float value);

    // Phase 18.2: in-place operations
    void add_inplace(const Tensor& other);
    void multiply_inplace(const Tensor& other);
    void scale_inplace(float scalar);

    // Phase 18.3: reusable memory buffer
    void resize_for_reuse(const std::vector<size_t>& shape, float initial_value = 0.0f);
    size_t data_capacity() const;

private:
    std::vector<size_t> shape_;
    std::vector<float> data_;

    static size_t calculate_size(
        const std::vector<size_t>& shape
    );
};

Tensor add(const Tensor& a, const Tensor& b);
Tensor multiply(const Tensor& a, const Tensor& b);

Tensor matmul(const Tensor& a, const Tensor& b);
Tensor transpose(const Tensor& input);

Tensor softmax(const Tensor& input);

} // namespace nm

#endif
