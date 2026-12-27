#include <algorithm>
#include "quantization.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

using namespace nm;

static int passed = 0;
static int failed = 0;

void check(bool condition, const std::string& name) {
    if (condition) {
        std::cout << "[PASS] " << name << "\n";
        ++passed;
    } else {
        std::cout << "[FAIL] " << name << "\n";
        ++failed;
    }
}

Tensor sample_tensor() {
    return Tensor(
        {2, 4},
        std::vector<float>{
            -1.0f, -0.75f, -0.5f, -0.25f,
             0.0f,  0.25f,  0.5f,  1.0f
        }
    );
}

float max_error(const Tensor& a, const Tensor& b) {
    if (a.data().size() != b.data().size()) {
        return std::numeric_limits<float>::infinity();
    }

    float result = 0.0f;

    for (size_t i = 0; i < a.data().size(); ++i) {
        result = std::max(
            result,
            std::fabs(a.data()[i] - b.data()[i])
        );
    }

    return result;
}

void test_int8() {
    Tensor original = sample_tensor();

    QuantizedTensor quantized;
    Tensor restored({1}, std::vector<float>{0.0f});
    std::string error;

    bool encoded = Quantization::quantize_int8(
        original,
        quantized,
        &error
    );

    check(encoded, "INT8 quantization");

    if (!encoded) {
        std::cout << error << "\n";
        return;
    }

    check(
        quantized.bits == 8,
        "INT8 bit width"
    );

    check(
        quantized.data.size() == original.numel(),
        "INT8 storage size"
    );

    bool decoded = Quantization::dequantize(
        quantized,
        restored,
        &error
    );

    check(decoded, "INT8 dequantization");

    if (decoded) {
        check(
            restored.shape() == original.shape(),
            "INT8 shape preserved"
        );

        check(
            max_error(original, restored) <=
                quantized.scale * 0.51f,
            "INT8 quantization error bound"
        );
    }
}

void test_int4() {
    Tensor original = sample_tensor();

    QuantizedTensor quantized;
    Tensor restored({1}, std::vector<float>{0.0f});
    std::string error;

    bool encoded = Quantization::quantize_int4(
        original,
        quantized,
        &error
    );

    check(encoded, "INT4 quantization");

    if (!encoded) {
        std::cout << error << "\n";
        return;
    }

    check(
        quantized.bits == 4,
        "INT4 bit width"
    );

    check(
        quantized.data.size() == (original.numel() + 1) / 2,
        "INT4 packed storage size"
    );

    bool decoded = Quantization::dequantize(
        quantized,
        restored,
        &error
    );

    check(decoded, "INT4 dequantization");

    if (decoded) {
        check(
            restored.shape() == original.shape(),
            "INT4 shape preserved"
        );

        check(
            max_error(original, restored) <=
                quantized.scale * 0.51f,
            "INT4 quantization error bound"
        );
    }
}

void test_odd_int4() {
    Tensor original(
        {3},
        std::vector<float>{-1.0f, 0.0f, 1.0f}
    );

    QuantizedTensor quantized;

    bool encoded = Quantization::quantize_int4(
        original,
        quantized
    );

    check(encoded, "Odd-length INT4 quantization");

    if (encoded) {
        check(
            quantized.data.size() == 2,
            "Odd-length INT4 uses two bytes"
        );

        check(
            (quantized.data.back() & 0xF0) == 0,
            "Unused INT4 nibble is zero"
        );
    }
}

void test_zero_tensor() {
    Tensor original(
        {2, 2},
        std::vector<float>{0.0f, 0.0f, 0.0f, 0.0f}
    );

    QuantizedTensor q8;
    QuantizedTensor q4;

    bool a = Quantization::quantize_int8(original, q8);
    bool b = Quantization::quantize_int4(original, q4);

    check(a && b, "Zero tensor quantization");

    if (a && b) {
        Tensor restored8({1}, std::vector<float>{0.0f});
        Tensor restored4({1}, std::vector<float>{0.0f});

        bool d8 = Quantization::dequantize(q8, restored8);
        bool d4 = Quantization::dequantize(q4, restored4);

        check(d8 && d4, "Zero tensor dequantization");

        if (d8 && d4) {
            check(
                max_error(original, restored8) == 0.0f &&
                max_error(original, restored4) == 0.0f,
                "Zero tensor remains zero"
            );
        }
    }
}

void test_non_finite() {
    Tensor original(
        {2},
        std::vector<float>{
            1.0f,
            std::numeric_limits<float>::quiet_NaN()
        }
    );

    QuantizedTensor output;

    check(
        !Quantization::quantize_int8(original, output),
        "Reject NaN input"
    );

    Tensor infinity(
        {2},
        std::vector<float>{
            1.0f,
            std::numeric_limits<float>::infinity()
        }
    );

    check(
        !Quantization::quantize_int4(infinity, output),
        "Reject infinity input"
    );
}

void test_save_load_int8() {
    Tensor original = sample_tensor();

    QuantizedTensor saved;
    std::string error;

    bool encoded = Quantization::quantize_int8(
        original,
        saved,
        &error
    );

    check(encoded, "Prepare INT8 file");

    if (!encoded) {
        return;
    }

    const std::string path = "build/test_int8.nmq";

    check(
        Quantization::save(path, saved, &error),
        "Save INT8 file"
    );

    // Verify the new binary magic and legacy NanoMind compatibility.
    {
        std::ifstream input(path, std::ios::binary);
        char magic[8] = {};
        input.read(magic, sizeof(magic));

        check(
            input && std::string(magic, 8) == std::string("GEMQUAN1", 8),
            "New GeMind quantization magic"
        );

        std::ifstream source(path, std::ios::binary);
        std::vector<char> bytes(
            (std::istreambuf_iterator<char>(source)),
            std::istreambuf_iterator<char>()
        );

        const std::string legacy_magic("NMQUANT1", 8);
        if (bytes.size() >= 8) {
            std::copy(
                legacy_magic.begin(),
                legacy_magic.end(),
                bytes.begin()
            );
        }

        const std::string legacy_path = "build/test_int8_legacy.nmq";
        std::ofstream legacy(
            legacy_path,
            std::ios::binary
        );
        legacy.write(bytes.data(), bytes.size());
        legacy.close();

        QuantizedTensor legacy_loaded;
        check(
            Quantization::load(legacy_path, legacy_loaded, &error),
            "Legacy NanoMind INT8 quantization load"
        );

        if (legacy_loaded.data.size() == saved.data.size()) {
            check(
                legacy_loaded.bits == saved.bits &&
                legacy_loaded.shape == saved.shape &&
                legacy_loaded.scale == saved.scale &&
                legacy_loaded.data == saved.data,
                "Legacy INT8 data preserved"
            );
        }

        std::remove(legacy_path.c_str());
    }

    QuantizedTensor loaded;

    bool loaded_ok = Quantization::load(
        path,
        loaded,
        &error
    );

    check(loaded_ok, "Load INT8 file");

    if (loaded_ok) {
        check(
            loaded.bits == saved.bits &&
            loaded.shape == saved.shape &&
            loaded.scale == saved.scale &&
            loaded.data == saved.data,
            "INT8 file data preserved"
        );
    } else {
        std::cout << error << "\n";
    }

    std::remove(path.c_str());
}

void test_save_load_int4() {
    Tensor original = sample_tensor();

    QuantizedTensor saved;

    bool encoded = Quantization::quantize_int4(
        original,
        saved
    );

    check(encoded, "Prepare INT4 file");

    if (!encoded) {
        return;
    }

    const std::string path = "build/test_int4.nmq";

    check(
        Quantization::save(path, saved),
        "Save INT4 file"
    );

    QuantizedTensor loaded;

    bool loaded_ok = Quantization::load(
        path,
        loaded
    );

    check(loaded_ok, "Load INT4 file");

    if (loaded_ok) {
        check(
            loaded.bits == saved.bits &&
            loaded.shape == saved.shape &&
            loaded.scale == saved.scale &&
            loaded.data == saved.data,
            "INT4 file data preserved"
        );
    }

    std::remove(path.c_str());
}

void test_corrupted_file() {
    const std::string path = "build/corrupt_quant.nmq";

    {
        std::ofstream file(path, std::ios::binary);
        file << "NOTNMQ!!";
    }

    QuantizedTensor tensor;

    check(
        !Quantization::load(path, tensor),
        "Reject corrupted quantized file"
    );

    std::remove(path.c_str());
}

void test_invalid_quantized_tensor() {
    QuantizedTensor tensor;

    tensor.shape = {4};
    tensor.bits = 8;
    tensor.scale = 1.0f;
    tensor.original_elements = 4;
    tensor.data = {1, 2, 3};

    check(
        !Quantization::validate(tensor),
        "Reject incorrect quantized data size"
    );
}

int main() {
    std::cout << "NanoMind Quantization Tests\n";
    std::cout << "===========================\n";

    test_int8();
    test_int4();
    test_odd_int4();
    test_zero_tensor();
    test_non_finite();
    test_save_load_int8();
    test_save_load_int4();
    test_corrupted_file();
    test_invalid_quantized_tensor();

    std::cout << "\n===========================\n";
    std::cout << "Passed: " << passed << "\n";
    std::cout << "Failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}
