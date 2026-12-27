#include "tensor.h"
#include "cpu_backend.h"
#include "memory_profiler.h"

#include <cmath>
#include <limits>
#include <stdexcept>
#include <algorithm>
#include <utility>

namespace nm {

size_t Tensor::calculate_size(
    const std::vector<size_t>& shape
) {
    if (shape.empty()) {
        throw std::invalid_argument("Tensor shape cannot be empty");
    }

    size_t total = 1;

    for (size_t dim : shape) {
        if (dim == 0) {
            throw std::invalid_argument("Dimension cannot be zero");
        }

        if (total > std::numeric_limits<size_t>::max() / dim) {
            throw std::overflow_error("Tensor size overflow");
        }

        total *= dim;
    }

    return total;
}

Tensor::Tensor(
    const std::vector<size_t>& shape,
    float initial_value
) : shape_(shape),
    data_(calculate_size(shape), initial_value) {
    MemoryProfiler::record_allocation(
        data_.size() * sizeof(float)
    );
}

Tensor::Tensor(
    const std::vector<size_t>& shape,
    const std::vector<float>& values
) : shape_(shape), data_(values) {
    if (calculate_size(shape) != values.size()) {
        throw std::invalid_argument("Shape and data size mismatch");
    }

    MemoryProfiler::record_allocation(
        data_.size() * sizeof(float)
    );
}

Tensor::Tensor(const Tensor& other)
    : shape_(other.shape_),
      data_(other.data_) {
    MemoryProfiler::record_allocation(
        data_.size() * sizeof(float)
    );
}

Tensor::Tensor(Tensor&& other) noexcept
    : shape_(std::move(other.shape_)),
      data_(std::move(other.data_)) {
    other.shape_.clear();
    other.data_.clear();
}

Tensor& Tensor::operator=(const Tensor& other) {
    if (this == &other) return *this;

    const size_t old_bytes = data_.size() * sizeof(float);

    std::vector<size_t> new_shape(other.shape_);
    std::vector<float> new_data(other.data_);

    shape_.swap(new_shape);
    data_.swap(new_data);

    const size_t new_bytes = data_.size() * sizeof(float);

    MemoryProfiler::record_deallocation(old_bytes);
    MemoryProfiler::record_allocation(new_bytes);

    return *this;
}

Tensor& Tensor::operator=(Tensor&& other) noexcept {
    if (this == &other) return *this;

    const size_t old_bytes = data_.size() * sizeof(float);

    shape_ = std::move(other.shape_);
    data_ = std::move(other.data_);

    other.shape_.clear();
    other.data_.clear();

    MemoryProfiler::record_deallocation(old_bytes);

    return *this;
}

Tensor::~Tensor() {
    MemoryProfiler::record_deallocation(
        data_.size() * sizeof(float)
    );
}

const std::vector<size_t>& Tensor::shape() const {
    return shape_;
}

const std::vector<float>& Tensor::data() const {
    return data_;
}


float* Tensor::mutable_data() {
    return data_.data();
}

size_t Tensor::ndim() const {
    return shape_.size();
}

size_t Tensor::numel() const {
    return data_.size();
}

float& Tensor::at(size_t index) {
    return data_.at(index);
}

float Tensor::at(size_t index) const {
    return data_.at(index);
}

float& Tensor::at2d(size_t row, size_t col) {
    if (ndim() != 2 || row >= shape_[0] || col >= shape_[1]) {
        throw std::out_of_range("Invalid 2D tensor index");
    }

    return data_[row * shape_[1] + col];
}

float Tensor::at2d(size_t row, size_t col) const {
    if (ndim() != 2 || row >= shape_[0] || col >= shape_[1]) {
        throw std::out_of_range("Invalid 2D tensor index");
    }

    return data_[row * shape_[1] + col];
}

void Tensor::fill(float value) {
    std::fill(data_.begin(), data_.end(), value);
}

void Tensor::add_inplace(const Tensor& other) {
    if (shape_ != other.shape_) {
        throw std::invalid_argument("In-place add shape mismatch");
    }

    for (size_t i = 0; i < data_.size(); ++i) {
        data_[i] += other.data_[i];
    }
}

void Tensor::multiply_inplace(const Tensor& other) {
    if (shape_ != other.shape_) {
        throw std::invalid_argument("In-place multiply shape mismatch");
    }

    for (size_t i = 0; i < data_.size(); ++i) {
        data_[i] *= other.data_[i];
    }
}

void Tensor::scale_inplace(float scalar) {
    for (float& value : data_) {
        value *= scalar;
    }
}

void Tensor::resize_for_reuse(
    const std::vector<size_t>& shape,
    float initial_value
) {
    const size_t new_size = calculate_size(shape);
    const size_t old_size = data_.size();

    std::vector<size_t> new_shape(shape);

    data_.resize(new_size, initial_value);
    shape_.swap(new_shape);

    if (new_size > old_size) {
        MemoryProfiler::record_allocation(
            (new_size - old_size) * sizeof(float)
        );
    } else if (new_size < old_size) {
        MemoryProfiler::record_deallocation(
            (old_size - new_size) * sizeof(float)
        );
    }
}

size_t Tensor::data_capacity() const {
    return data_.capacity();
}

Tensor add(const Tensor& a, const Tensor& b) {
    if (a.shape() != b.shape()) {
        throw std::invalid_argument("Add shape mismatch");
    }

    Tensor result(a.shape());

    for (size_t i = 0; i < a.numel(); ++i) {
        result.at(i) = a.at(i) + b.at(i);
    }

    return result;
}

Tensor multiply(const Tensor& a, const Tensor& b) {
    if (a.shape() != b.shape()) {
        throw std::invalid_argument("Multiply shape mismatch");
    }

    Tensor result(a.shape());

    for (size_t i = 0; i < a.numel(); ++i) {
        result.at(i) = a.at(i) * b.at(i);
    }

    return result;
}

Tensor matmul(const Tensor& a, const Tensor& b) {
    if (a.ndim() != 2 || b.ndim() != 2) {
        throw std::invalid_argument("Matmul requires 2D tensors");
    }

    size_t rows = a.shape()[0];
    size_t inner = a.shape()[1];
    size_t cols = b.shape()[1];

    if (inner != b.shape()[0]) {
        throw std::invalid_argument("Matmul dimension mismatch");
    }

    Tensor result({rows, cols}, 0.0f);

    cpu::matmul_f32(
        a.data().data(),
        b.data().data(),
        &result.at(0),
        rows,
        inner,
        cols
    );

    return result;
}

Tensor transpose(const Tensor& input) {
    if (input.ndim() != 2) {
        throw std::invalid_argument("Transpose requires 2D tensor");
    }

    size_t rows = input.shape()[0];
    size_t cols = input.shape()[1];

    Tensor result({cols, rows});

    for (size_t i = 0; i < rows; ++i) {
        for (size_t j = 0; j < cols; ++j) {
            result.at2d(j, i) = input.at2d(i, j);
        }
    }

    return result;
}

Tensor softmax(const Tensor& input) {
    if (input.ndim() == 0) {
        throw std::invalid_argument("Invalid softmax input");
    }

    Tensor result(input.shape());

    size_t width = input.shape().back();
    size_t rows = input.numel() / width;

    for (size_t r = 0; r < rows; ++r) {
        size_t offset = r * width;

        float maximum = input.at(offset);

        for (size_t i = 1; i < width; ++i) {
            maximum = std::max(
                maximum,
                input.at(offset + i)
            );
        }

        double sum = 0.0;

        for (size_t i = 0; i < width; ++i) {
            float value = std::exp(
                input.at(offset + i) - maximum
            );

            result.at(offset + i) = value;
            sum += value;
        }

        if (sum == 0.0 || !std::isfinite(sum)) {
            throw std::runtime_error("Softmax numerical error");
        }

        for (size_t i = 0; i < width; ++i) {
            result.at(offset + i) =
                static_cast<float>(result.at(offset + i) / sum);
        }
    }

    return result;
}

} // namespace nm
