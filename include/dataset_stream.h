#ifndef NANOMIND_DATASET_STREAM_H
#define NANOMIND_DATASET_STREAM_H

#include "dataset.h"
#include "tokenizer_training.h"

#include <cstddef>
#include <fstream>
#include <string>
#include <vector>

namespace nm {
namespace data {

class DatasetStream {
public:
    DatasetStream();

    bool open(
        const std::string& path,
        const DatasetConfig& config = DatasetConfig(),
        std::string* error = nullptr
    );

    bool next(
        std::string& sample,
        bool& has_sample,
        std::string* error = nullptr
    );

    void close();
    bool is_open() const;

    size_t samples_read() const;

private:
    std::ifstream file_;
    DatasetConfig config_;
    size_t samples_read_;
    bool opened_;

    bool parse_jsonl(
        const std::string& line,
        std::string& output,
        std::string* error
    ) const;
};

struct StreamingTokenizationResult {
    size_t samples_processed = 0;
    size_t tokens_processed = 0;
};

class StreamingTokenizationPipeline {
public:
    bool run(
        DatasetStream& stream,
        const TokenizerTrainer& trainer,
        std::vector<std::vector<int>>& output,
        StreamingTokenizationResult* result = nullptr,
        std::string* error = nullptr,
        size_t max_samples = 0
    ) const;
};

}
}

#endif
