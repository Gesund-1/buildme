#ifndef GEMIND_MODEL_LOADER_H
#define GEMIND_MODEL_LOADER_H

#include "model_runner.h"
#include "tokenizer.h"

#include <string>

namespace nm {

class GemindModelLoader {
public:
    static bool load(
        const std::string& package_path,
        ModelRunner& model,
        Tokenizer& tokenizer,
        std::string* error = nullptr
    );
};

} // namespace nm

#endif
