#ifndef GEMIND_SAFETENSORS_READER_H
#define GEMIND_SAFETENSORS_READER_H

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace nm {

struct SafeTensorInfo {
    std::string name;
    std::string dtype;
    std::vector<size_t> shape;
    uint64_t data_begin = 0;
    uint64_t data_end = 0;

    uint64_t byte_size() const {
        return data_end - data_begin;
    }
};

class SafetensorsReader {
public:
    static constexpr uint64_t MAX_HEADER_SIZE =
        64ULL * 1024ULL * 1024ULL;

    bool open(
        const std::string& path,
        std::string* error = nullptr
    );

    bool has_tensor(const std::string& name) const;

    bool tensor_info(
        const std::string& name,
        SafeTensorInfo& info
    ) const;

    bool read_tensor_bytes(
        const std::string& name,
        std::vector<uint8_t>& output,
        std::string* error = nullptr
    ) const;

    const std::unordered_map<std::string, SafeTensorInfo>&
    tensors() const {
        return tensors_;
    }

    uint64_t data_size() const {
        return data_size_;
    }

private:
    std::string path_;
    uint64_t data_start_ = 0;
    uint64_t data_size_ = 0;

    std::unordered_map<std::string, SafeTensorInfo> tensors_;
};

}

#endif
