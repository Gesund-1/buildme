#ifndef NANOMIND_TEXT_PREPROCESSOR_H
#define NANOMIND_TEXT_PREPROCESSOR_H

#include <string>

namespace nm {
namespace data {

struct TextPreprocessorConfig {
    bool normalize_newlines = true;
    bool trim_whitespace = true;
    bool collapse_whitespace = false;
    bool remove_control_chars = false;
};

class TextPreprocessor {
public:
    explicit TextPreprocessor(
        const TextPreprocessorConfig& config = TextPreprocessorConfig()
    );

    std::string process(const std::string& text) const;

    const TextPreprocessorConfig& config() const;

private:
    TextPreprocessorConfig config_;
};

}
}

#endif
