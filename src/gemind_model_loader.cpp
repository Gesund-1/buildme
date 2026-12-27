#include "gemind_model_loader.h"

#include "gemind_container.h"
#include "gemind_packager.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>
#include <unistd.h>

namespace nm {
namespace {

void set_error(std::string* error, const std::string& message) {
    if (error) *error = message;
}

class TemporaryFile {
public:
    TemporaryFile() {
        const char* env = std::getenv("TMPDIR");
        std::string directory =
            (env && env[0] != '\0') ? env : ".";

        for (int attempt = 0; attempt < 2; ++attempt) {
            std::string pattern =
                directory + "/gemind-load-XXXXXX";

            std::vector<char> buffer(
                pattern.begin(), pattern.end()
            );
            buffer.push_back('\0');

            int fd = mkstemp(buffer.data());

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

bool write_section(
    const std::string& path,
    const std::vector<uint8_t>& data,
    std::string* error
) {
    std::ofstream output(
        path,
        std::ios::binary | std::ios::trunc
    );

    if (!output.is_open()) {
        set_error(error, "Cannot create temporary package file");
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
        set_error(error, "Cannot write temporary package file");
        return false;
    }

    return true;
}

} // namespace

bool GemindModelLoader::load(
    const std::string& package_path,
    ModelRunner& model,
    Tokenizer& tokenizer,
    std::string* error
) {
    // Validate the entire package before loading runtime objects.
    if (!GemindPackager::validate(package_path, error)) {
        return false;
    }

    GemindContainer container;

    if (!container.load(package_path, error)) {
        return false;
    }

    const bool quantized =
        container.has_section("MODEL_QUANT");

    const std::string model_section =
        quantized ? "MODEL_QUANT" : "MODEL_FP32";

    std::vector<uint8_t> model_data;
    std::vector<uint8_t> tokenizer_data;

    if (!container.get_section(model_section, model_data) ||
        !container.get_section("TOKENIZER", tokenizer_data)) {
        set_error(error, "Package is missing model or tokenizer section");
        return false;
    }

    TemporaryFile model_temp;
    TemporaryFile tokenizer_temp;

    if (!model_temp.valid() || !tokenizer_temp.valid()) {
        set_error(error, "Cannot create runtime temporary files");
        return false;
    }

    if (!write_section(model_temp.path(), model_data, error) ||
        !write_section(tokenizer_temp.path(), tokenizer_data, error)) {
        return false;
    }

    // Load into temporary objects first. The caller's objects are only
    // replaced after both model and tokenizer have loaded successfully.
    ModelRunner new_model;
    Tokenizer new_tokenizer;

    bool model_loaded = quantized
        ? new_model.load_quantized(model_temp.path(), error)
        : new_model.load(model_temp.path(), error);

    if (!model_loaded) {
        return false;
    }

    if (!new_tokenizer.load(tokenizer_temp.path())) {
        set_error(error, "Cannot load tokenizer from package");
        return false;
    }

    double rope_theta = 10000.0;
    float rms_norm_epsilon = 1e-5f;
    uint32_t rope_layout = 0;

    if (!GemindPackager::read_architecture(
            package_path,
            rope_theta,
            rms_norm_epsilon,
            rope_layout,
            error)) {
        return false;
    }

    if (!new_model.configure_architecture(
            rope_theta,
            rms_norm_epsilon,
            rope_layout,
            error)) {
        return false;
    }

    if (!new_model.ready()) {
        set_error(error, "Loaded model is not ready");
        return false;
    }

    if (new_model.config().vocab_size != new_tokenizer.vocab_size()) {
        set_error(error, "Model/tokenizer vocabulary mismatch");
        return false;
    }

    if (new_model.config().context_length == 0) {
        set_error(error, "Invalid model context length");
        return false;
    }

    model = std::move(new_model);
    tokenizer = std::move(new_tokenizer);

    if (error) error->clear();
    return true;
}

} // namespace nm
