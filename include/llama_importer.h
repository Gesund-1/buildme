#ifndef GEMIND_LLAMA_IMPORTER_H
#define GEMIND_LLAMA_IMPORTER_H

#include <string>

namespace nm {

class LlamaImporter {
public:
    static bool import_safetensors(
        const std::string& config_path,
        const std::string& safetensors_path,
        const std::string& output_path,
        std::string* error = nullptr
    );
};

} // namespace nm

#endif
