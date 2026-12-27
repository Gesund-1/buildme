#include "gemind_packager.h"

#include "gemind_container.h"
#include "model_loader.h"
#include "tokenizer.h"

#include <cstdio>
#include <cmath>
#include <iomanip>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>
#include <unistd.h>

namespace nm {
namespace {

constexpr uint16_t SECTION_REQUIRED = 1;

void set_error(std::string* error, const std::string& message) {
    if (error) *error = message;
}

bool read_file(
    const std::string& path,
    std::vector<uint8_t>& data,
    std::string* error
) {
    std::ifstream input(path, std::ios::binary);

    if (!input.is_open()) {
        set_error(error, "Cannot open input file: " + path);
        return false;
    }

    input.seekg(0, std::ios::end);
    const std::streampos end = input.tellg();

    if (end < 0 ||
        static_cast<uint64_t>(end) > GemindContainer::MAX_FILE_SIZE ||
        static_cast<uint64_t>(end) >
            static_cast<uint64_t>(std::numeric_limits<size_t>::max())) {
        set_error(error, "Invalid or oversized input file: " + path);
        return false;
    }

    const size_t size = static_cast<size_t>(end);
    std::vector<uint8_t> result(size);

    input.seekg(0, std::ios::beg);

    if (size != 0) {
        input.read(
            reinterpret_cast<char*>(result.data()),
            static_cast<std::streamsize>(size)
        );
    }

    if (!input.good() && !input.eof()) {
        set_error(error, "Failed reading input file: " + path);
        return false;
    }

    if (static_cast<size_t>(input.gcount()) != size && size != 0) {
        set_error(error, "Incomplete input file read: " + path);
        return false;
    }

    data = std::move(result);
    return true;
}

bool write_file(
    const std::string& path,
    const std::vector<uint8_t>& data,
    std::string* error
) {
    std::ofstream output(
        path,
        std::ios::binary | std::ios::trunc
    );

    if (!output.is_open()) {
        set_error(error, "Cannot create temporary file");
        return false;
    }

    if (!data.empty()) {
        output.write(
            reinterpret_cast<const char*>(data.data()),
            static_cast<std::streamsize>(data.size())
        );
    }

    output.flush();

    if (!output.good()) {
        set_error(error, "Failed writing temporary file");
        return false;
    }

    return true;
}

class TemporaryFile {
public:
    TemporaryFile() {
        const char* tmp_env = std::getenv("TMPDIR");
        std::string directory =
            (tmp_env && tmp_env[0] != '\0') ? tmp_env : ".";

        for (int attempt = 0; attempt < 2; ++attempt) {
            std::string pattern =
                directory + "/gemind-pack-XXXXXX";

            std::vector<char> buffer(
                pattern.begin(), pattern.end()
            );
            buffer.push_back('\0');

            const int fd = mkstemp(buffer.data());

            if (fd >= 0) {
                path_ = buffer.data();
                close(fd);
                return;
            }

            directory = ".";
        }
    }

    ~TemporaryFile() {
        if (!path_.empty()) {
            std::remove(path_.c_str());
        }
    }

    bool valid() const {
        return !path_.empty();
    }

    const std::string& path() const {
        return path_;
    }

private:
    std::string path_;
};

std::string make_metadata_v1(
    const std::string& model_type,
    const ModelConfig& config,
    size_t tokenizer_vocab
) {
    std::ostringstream out;

    out << "GEMIND_PACKAGE_1\n";
    out << "model_type=" << model_type << "\n";
    out << "container_version="
        << GemindContainer::FORMAT_VERSION << "\n";
    out << "model_format_version=1\n";
    out << "tokenizer_format=GEMIND_VOCAB_1\n";
    out << "vocab_size=" << config.vocab_size << "\n";
    out << "hidden_size=" << config.hidden_size << "\n";
    out << "num_layers=" << config.num_layers << "\n";
    out << "num_heads=" << config.num_heads << "\n";
    out << "num_kv_heads=" << config.num_kv_heads << "\n";
    out << "intermediate_size=" << config.intermediate_size << "\n";
    out << "context_length=" << config.context_length << "\n";
    out << "tokenizer_vocab_size=" << tokenizer_vocab << "\n";

    return out.str();
}

std::string make_metadata_v2(
    const std::string& model_type,
    const ModelConfig& config,
    size_t tokenizer_vocab
) {
    std::string result = make_metadata_v1(
        model_type, config, tokenizer_vocab
    );

    const std::string v1 = "GEMIND_PACKAGE_1";
    const std::string v2 = "GEMIND_PACKAGE_2";

    if (result.compare(0, v1.size(), v1) != 0) {
        return {};
    }

    result.replace(0, v1.size(), v2);

    std::ostringstream out;
    out << result;
    out << std::setprecision(17)
        << "rope_theta=" << config.rope_theta << "\n";
    out << std::setprecision(9)
        << "rms_norm_epsilon=" << config.rms_norm_epsilon << "\n";
    out << "rope_layout=" << config.rope_layout << "\n";

    return out.str();
}

bool parse_metadata_value(
    const std::string& line,
    const std::string& key,
    double& value
) {
    const std::string prefix = key + "=";

    if (line.compare(0, prefix.size(), prefix) != 0) {
        return false;
    }

    const std::string raw = line.substr(prefix.size());

    try {
        size_t used = 0;
        value = std::stod(raw, &used);
        return used == raw.size();
    } catch (...) {
        return false;
    }
}

bool parse_architecture_metadata(
    const std::string& metadata,
    double& rope_theta,
    float& rms_norm_epsilon,
    uint32_t& rope_layout,
    bool& is_v2,
    std::string* error
) {
    rope_theta = 10000.0;
    rms_norm_epsilon = 1e-5f;
    rope_layout = 0;
    is_v2 = false;

    const std::string v1 = "GEMIND_PACKAGE_1\n";
    const std::string v2 = "GEMIND_PACKAGE_2\n";

    if (metadata.compare(0, v1.size(), v1) == 0) {
        return true;
    }

    if (metadata.compare(0, v2.size(), v2) != 0) {
        set_error(error, "Unsupported package metadata version");
        return false;
    }

    std::istringstream input(metadata);
    std::vector<std::string> lines;
    std::string line;

    while (std::getline(input, line)) {
        lines.push_back(line);
    }

    if (lines.size() != 16) {
        set_error(error, "Invalid V2 metadata field count");
        return false;
    }

    double epsilon_value = 0.0;
    double layout_value = 0.0;

    if (!parse_metadata_value(
            lines[13], "rope_theta", rope_theta) ||
        !parse_metadata_value(
            lines[14], "rms_norm_epsilon", epsilon_value) ||
        !parse_metadata_value(
            lines[15], "rope_layout", layout_value)) {
        set_error(error, "Invalid architecture metadata fields");
        return false;
    }

    if (!std::isfinite(epsilon_value) ||
        epsilon_value <= 0.0 ||
        epsilon_value > std::numeric_limits<float>::max() ||
        !std::isfinite(layout_value) ||
        layout_value < 0.0 ||
        layout_value > 1.0 ||
        std::floor(layout_value) != layout_value) {
        set_error(error, "Architecture metadata value out of range");
        return false;
    }

    rms_norm_epsilon = static_cast<float>(epsilon_value);
    rope_layout = static_cast<uint32_t>(layout_value);
    is_v2 = true;
    return true;
}

bool validate_metadata(
    const std::string& actual,
    const std::string& model_type,
    const ModelConfig& model_config,
    size_t tokenizer_vocab,
    ModelConfig& output_config,
    std::string* error
) {
    const std::string expected_v1 = make_metadata_v1(
        model_type, model_config, tokenizer_vocab
    );

    if (actual == expected_v1) {
        output_config = model_config;
        return true;
    }

    double theta = 10000.0;
    float epsilon = 1e-5f;
    uint32_t layout = 0;
    bool is_v2 = false;

    if (!parse_architecture_metadata(
            actual, theta, epsilon, layout, is_v2, error)) {
        return false;
    }

    if (!is_v2) {
        set_error(error, "Package V1 metadata does not match model contents");
        return false;
    }

    ModelConfig candidate = model_config;
    candidate.rope_theta = theta;
    candidate.rms_norm_epsilon = epsilon;
    candidate.rope_layout = layout;

    if (!ModelLoader::validate_config(candidate, error)) {
        return false;
    }

    const std::string expected_v2 = make_metadata_v2(
        model_type, candidate, tokenizer_vocab
    );

    if (actual != expected_v2) {
        set_error(error, "Package V2 metadata does not match model contents");
        return false;
    }

    output_config = candidate;
    return true;
}

bool validate_inputs(
    const std::string& model_path,
    const std::string& tokenizer_path,
    bool quantized,
    ModelConfig& config,
    size_t& vocab_size,
    std::string* error
) {
    Tokenizer tokenizer;

    if (!tokenizer.load(tokenizer_path)) {
        set_error(error, "Cannot load tokenizer or invalid tokenizer file");
        return false;
    }

    vocab_size = tokenizer.vocab_size();

    if (quantized) {
        std::vector<ModelTensor> float_tensors;
        std::vector<ModelQuantizedTensor> quantized_tensors;

        if (!ModelLoader::load_quantized(
                model_path,
                config,
                float_tensors,
                quantized_tensors,
                error)) {
            return false;
        }

        if (float_tensors.empty() && quantized_tensors.empty()) {
            set_error(error, "Quantized model contains no tensors");
            return false;
        }
    } else {
        std::vector<ModelTensor> tensors;

        if (!ModelLoader::load(
                model_path,
                config,
                tensors,
                error)) {
            return false;
        }

        if (tensors.empty()) {
            set_error(error, "FP32 model contains no tensors");
            return false;
        }
    }

    if (config.vocab_size != vocab_size) {
        set_error(
            error,
            "Model/tokenizer vocabulary mismatch: model=" +
            std::to_string(config.vocab_size) +
            ", tokenizer=" + std::to_string(vocab_size)
        );
        return false;
    }

    return true;
}

bool pack(
    const std::string& model_path,
    const std::string& tokenizer_path,
    const std::string& output_path,
    bool quantized,
    double rope_theta,
    float rms_norm_epsilon,
    uint32_t rope_layout,
    std::string* error
) {
    ModelConfig config;
    size_t vocab_size = 0;

    if (!validate_inputs(
            model_path,
            tokenizer_path,
            quantized,
            config,
            vocab_size,
            error)) {
        return false;
    }

    config.rope_theta = rope_theta;
    config.rms_norm_epsilon = rms_norm_epsilon;
    config.rope_layout = rope_layout;

    if (!ModelLoader::validate_config(config, error)) {
        return false;
    }

    std::vector<uint8_t> model_data;
    std::vector<uint8_t> tokenizer_data;

    if (!read_file(model_path, model_data, error) ||
        !read_file(tokenizer_path, tokenizer_data, error)) {
        return false;
    }

    GemindContainer container;

    if (!container.add_section(
            quantized ? "MODEL_QUANT" : "MODEL_FP32",
            model_data,
            SECTION_REQUIRED,
            error)) {
        return false;
    }

    if (!container.add_section(
            "TOKENIZER",
            tokenizer_data,
            SECTION_REQUIRED,
            error)) {
        return false;
    }

    const std::string metadata = make_metadata_v2(
        quantized ? "quantized_mixed" : "fp32",
        config,
        vocab_size
    );

    std::vector<uint8_t> metadata_data(
        metadata.begin(),
        metadata.end()
    );

    if (!container.add_section(
            "METADATA",
            metadata_data,
            SECTION_REQUIRED,
            error)) {
        return false;
    }

    if (!container.save(output_path, error)) {
        return false;
    }

    if (error) error->clear();
    return true;
}

} // namespace

bool GemindPackager::pack_fp32(
    const std::string& model_path,
    const std::string& tokenizer_path,
    const std::string& output_path,
    std::string* error
) {
    return pack(
        model_path,
        tokenizer_path,
        output_path,
        false,
        10000.0,
        1e-5f,
        0,
        error
    );
}

bool GemindPackager::pack_quantized(
    const std::string& model_path,
    const std::string& tokenizer_path,
    const std::string& output_path,
    std::string* error
) {
    return pack(
        model_path,
        tokenizer_path,
        output_path,
        true,
        10000.0,
        1e-5f,
        0,
        error
    );
}

bool GemindPackager::pack_fp32(
    const std::string& model_path,
    const std::string& tokenizer_path,
    const std::string& output_path,
    double rope_theta,
    float rms_norm_epsilon,
    uint32_t rope_layout,
    std::string* error
) {
    return pack(
        model_path, tokenizer_path, output_path, false,
        rope_theta, rms_norm_epsilon, rope_layout, error
    );
}

bool GemindPackager::pack_quantized(
    const std::string& model_path,
    const std::string& tokenizer_path,
    const std::string& output_path,
    double rope_theta,
    float rms_norm_epsilon,
    uint32_t rope_layout,
    std::string* error
) {
    return pack(
        model_path, tokenizer_path, output_path, true,
        rope_theta, rms_norm_epsilon, rope_layout, error
    );
}

bool GemindPackager::validate(
    const std::string& package_path,
    std::string* error
) {
    GemindContainer container;

    if (!container.load(package_path, error)) {
        return false;
    }

    const bool has_fp32 = container.has_section("MODEL_FP32");
    const bool has_quant = container.has_section("MODEL_QUANT");

    if (has_fp32 == has_quant) {
        set_error(error, "Package must contain exactly one model section");
        return false;
    }

    std::vector<uint8_t> model_data;
    std::vector<uint8_t> tokenizer_data;
    std::vector<uint8_t> metadata_data;

    const std::string model_section =
        has_fp32 ? "MODEL_FP32" : "MODEL_QUANT";

    if (!container.get_section(model_section, model_data) ||
        !container.get_section("TOKENIZER", tokenizer_data) ||
        !container.get_section("METADATA", metadata_data)) {
        set_error(error, "Package is missing a required section");
        return false;
    }

    TemporaryFile model_temp;
    TemporaryFile tokenizer_temp;

    if (!model_temp.valid() || !tokenizer_temp.valid()) {
        set_error(error, "Cannot create validation temporary files");
        return false;
    }

    if (!write_file(model_temp.path(), model_data, error) ||
        !write_file(tokenizer_temp.path(), tokenizer_data, error)) {
        return false;
    }

    ModelConfig config;
    size_t vocab_size = 0;

    if (!validate_inputs(
            model_temp.path(),
            tokenizer_temp.path(),
            has_quant,
            config,
            vocab_size,
            error)) {
        return false;
    }

    const std::string actual_metadata(
        metadata_data.begin(),
        metadata_data.end()
    );

    ModelConfig metadata_config;

    if (!validate_metadata(
            actual_metadata,
            has_quant ? "quantized_mixed" : "fp32",
            config,
            vocab_size,
            metadata_config,
            error)) {
        return false;
    }

    if (error) error->clear();
    return true;
}

bool GemindPackager::read_architecture(
    const std::string& package_path,
    double& rope_theta,
    float& rms_norm_epsilon,
    uint32_t& rope_layout,
    std::string* error
) {
    GemindContainer container;

    if (!container.load(package_path, error)) {
        return false;
    }

    std::vector<uint8_t> data;

    if (!container.get_section("METADATA", data)) {
        set_error(error, "Package metadata section is missing");
        return false;
    }

    const std::string metadata(data.begin(), data.end());
    bool is_v2 = false;

    if (!parse_architecture_metadata(
            metadata,
            rope_theta,
            rms_norm_epsilon,
            rope_layout,
            is_v2,
            error)) {
        return false;
    }

    if (error) error->clear();
    return true;
}

} // namespace nm
