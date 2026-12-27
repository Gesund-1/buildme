#ifndef NANOMIND_DATASET_H
#define NANOMIND_DATASET_H

#include <cstddef>
#include <string>
#include <vector>

namespace nm {
namespace data {

enum class DatasetFormat {
    TXT,
    JSONL
};

struct DatasetConfig {
    DatasetFormat format = DatasetFormat::TXT;

    std::string text_field = "text";

    bool skip_empty_lines = true;
    bool trim_whitespace = true;

    size_t max_samples = 0;
    size_t max_line_length = 1024 * 1024;
};

class Dataset {
public:
    Dataset();

    bool load(
        const std::string& path,
        const DatasetConfig& config = DatasetConfig(),
        std::string* error = nullptr
    );

    void clear();

    size_t size() const;
    bool empty() const;

    const std::string& at(size_t index) const;
    const std::vector<std::string>& samples() const;

private:
    std::vector<std::string> samples_;
};

}
}

#endif
