#ifndef GEMIND_PACKAGER_H
#define GEMIND_PACKAGER_H

#include <cstdint>
#include <string>

namespace nm {

class GemindPackager {
public:
    static bool pack_fp32(
        const std::string& model_path,
        const std::string& tokenizer_path,
        const std::string& output_path,
        std::string* error = nullptr
    );

    static bool pack_quantized(
        const std::string& model_path,
        const std::string& tokenizer_path,
        const std::string& output_path,
        std::string* error = nullptr
    );

    static bool pack_fp32(
        const std::string& model_path,
        const std::string& tokenizer_path,
        const std::string& output_path,
        double rope_theta,
        float rms_norm_epsilon,
        uint32_t rope_layout,
        std::string* error = nullptr
    );

    static bool pack_quantized(
        const std::string& model_path,
        const std::string& tokenizer_path,
        const std::string& output_path,
        double rope_theta,
        float rms_norm_epsilon,
        uint32_t rope_layout,
        std::string* error = nullptr
    );

    static bool read_architecture(
        const std::string& package_path,
        double& rope_theta,
        float& rms_norm_epsilon,
        uint32_t& rope_layout,
        std::string* error = nullptr
    );

    static bool validate(
        const std::string& package_path,
        std::string* error = nullptr
    );
};

}

#endif
