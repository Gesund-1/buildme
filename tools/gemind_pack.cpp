#include "gemind_packager.h"

#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>

static void print_usage() {
    std::cerr
        << "GeMind Packager 0.7.0\n"
        << "Usage:\n"
        << "  gemind_pack fp32 <model.nm> <tokenizer.nmv> <output.gemind>\n"
        << "  gemind_pack quantized <model.nmqm> <tokenizer.nmv> <output.gemind>\n"
        << "  gemind_pack fp32 <model.nm> <tokenizer.nmv> <output.gemind> <rope_theta> <rms_norm_epsilon> <rope_layout>\n"
        << "  gemind_pack quantized <model.nmqm> <tokenizer.nmv> <output.gemind> <rope_theta> <rms_norm_epsilon> <rope_layout>\n";
}

static bool parse_architecture(
    char** argv,
    double& rope_theta,
    float& rms_norm_epsilon,
    uint32_t& rope_layout
) {
    char* end = nullptr;

    errno = 0;
    rope_theta = std::strtod(argv[5], &end);

    if (errno != 0 || end == argv[5] || *end != '\0' ||
        !std::isfinite(rope_theta) || rope_theta <= 0.0) {
        std::cerr << "Invalid rope_theta: " << argv[5] << '\n';
        return false;
    }

    errno = 0;
    end = nullptr;
    const double epsilon_value = std::strtod(argv[6], &end);

    if (errno != 0 || end == argv[6] || *end != '\0' ||
        !std::isfinite(epsilon_value) ||
        epsilon_value <= 0.0 ||
        epsilon_value > std::numeric_limits<float>::max()) {
        std::cerr << "Invalid rms_norm_epsilon: " << argv[6] << '\n';
        return false;
    }

    rms_norm_epsilon = static_cast<float>(epsilon_value);

    errno = 0;
    end = nullptr;
    const unsigned long layout_value = std::strtoul(argv[7], &end, 10);

    if (errno != 0 || end == argv[7] || *end != '\0' ||
        layout_value > 1) {
        std::cerr << "Invalid rope_layout: expected 0 or 1\n";
        return false;
    }

    rope_layout = static_cast<uint32_t>(layout_value);
    return true;
}

int main(int argc, char** argv) {
    if (argc != 5 && argc != 8) {
        print_usage();
        return 1;
    }

    const std::string type = argv[1];
    const std::string model = argv[2];
    const std::string tokenizer = argv[3];
    const std::string output = argv[4];

    if (type != "fp32" && type != "quantized") {
        std::cerr << "Unknown model type: " << type << '\n';
        print_usage();
        return 1;
    }

    std::string error;
    bool packed = false;

    if (argc == 5) {
        if (type == "fp32") {
            packed = nm::GemindPackager::pack_fp32(
                model, tokenizer, output, &error
            );
        } else {
            packed = nm::GemindPackager::pack_quantized(
                model, tokenizer, output, &error
            );
        }
    } else {
        double rope_theta = 10000.0;
        float rms_norm_epsilon = 1e-5f;
        uint32_t rope_layout = 0;

        if (!parse_architecture(
                argv,
                rope_theta,
                rms_norm_epsilon,
                rope_layout)) {
            return 1;
        }

        if (type == "fp32") {
            packed = nm::GemindPackager::pack_fp32(
                model,
                tokenizer,
                output,
                rope_theta,
                rms_norm_epsilon,
                rope_layout,
                &error
            );
        } else {
            packed = nm::GemindPackager::pack_quantized(
                model,
                tokenizer,
                output,
                rope_theta,
                rms_norm_epsilon,
                rope_layout,
                &error
            );
        }
    }

    if (!packed) {
        std::cerr << "Package creation failed: " << error << '\n';
        return 1;
    }

    if (!nm::GemindPackager::validate(output, &error)) {
        std::cerr << "Package validation failed: " << error << '\n';
        return 1;
    }

    double verified_theta = 0.0;
    float verified_epsilon = 0.0f;
    uint32_t verified_layout = 0;

    if (!nm::GemindPackager::read_architecture(
            output,
            verified_theta,
            verified_epsilon,
            verified_layout,
            &error)) {
        std::cerr << "Architecture metadata verification failed: "
                  << error << '\n';
        return 1;
    }

    std::cout << "Package created and validated successfully\n";
    std::cout << "Type: " << type << '\n';
    std::cout << "Output: " << output << '\n';
    std::cout << "RoPE theta: " << verified_theta << '\n';
    std::cout << "RMSNorm epsilon: " << verified_epsilon << '\n';
    std::cout << "RoPE layout: " << verified_layout << '\n';

    return 0;
}
