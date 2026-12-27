#include "safetensors_reader.h"

#include <cstdio>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace nm;

static int passed = 0;
static int failed = 0;

static void check(bool condition, const std::string& name) {
    if (condition) {
        std::cout << "[PASS] " << name << "\n";
        ++passed;
    } else {
        std::cout << "[FAIL] " << name << "\n";
        ++failed;
    }
}

static void write_file(
    const std::string& path,
    const std::string& header,
    const std::vector<uint8_t>& payload
) {
    std::ofstream file(path, std::ios::binary);

    uint64_t length = header.size();

    for (unsigned i = 0; i < 8; ++i) {
        file.put(static_cast<char>((length >> (i * 8)) & 0xFF));
    }

    file.write(header.data(), static_cast<std::streamsize>(header.size()));

    if (!payload.empty()) {
        file.write(
            reinterpret_cast<const char*>(payload.data()),
            static_cast<std::streamsize>(payload.size())
        );
    }
}

static void test_valid_multiple_dtypes() {
    const std::string path = "build/test_safetensors_valid.tmp";

    const std::string header =
        "{\"f32\":{\"dtype\":\"F32\",\"shape\":[2],\"data_offsets\":[0,8]},"
        "\"f16\":{\"dtype\":\"F16\",\"shape\":[2],\"data_offsets\":[8,12]},"
        "\"bf16\":{\"dtype\":\"BF16\",\"shape\":[2],\"data_offsets\":[12,16]},"
        "\"__metadata__\":{\"format\":\"pt\"}}";

    std::vector<uint8_t> payload = {
        1, 2, 3, 4, 5, 6, 7, 8,
        9, 10, 11, 12,
        13, 14, 15, 16
    };

    write_file(path, header, payload);

    SafetensorsReader reader;
    std::string error;

    bool opened = reader.open(path, &error);
    check(opened, "Open valid Safetensors file");

    if (opened) {
        check(reader.has_tensor("f32"), "F32 tensor found");
        check(reader.has_tensor("f16"), "F16 tensor found");
        check(reader.has_tensor("bf16"), "BF16 tensor found");
        check(!reader.has_tensor("missing"), "Missing tensor detected");

        SafeTensorInfo info;

        check(
            reader.tensor_info("f32", info) &&
            info.dtype == "F32" &&
            info.shape.size() == 1 &&
            info.shape[0] == 2 &&
            info.byte_size() == 8,
            "F32 metadata is correct"
        );

        check(
            reader.tensor_info("f16", info) &&
            info.dtype == "F16" &&
            info.byte_size() == 4,
            "F16 metadata is correct"
        );

        check(
            reader.tensor_info("bf16", info) &&
            info.dtype == "BF16" &&
            info.byte_size() == 4,
            "BF16 metadata is correct"
        );

        std::vector<uint8_t> bytes;

        check(
            reader.read_tensor_bytes("f16", bytes, &error) &&
            bytes == std::vector<uint8_t>({9, 10, 11, 12}),
            "Read selected tensor payload"
        );

        check(
            reader.data_size() == payload.size(),
            "Data section size is correct"
        );
    }

    std::remove(path.c_str());
}

static void test_truncated_header() {
    const std::string path = "build/test_safetensors_truncated.tmp";

    {
        std::ofstream file(path, std::ios::binary);
        file.put(100);
        file.put(0);
    }

    SafetensorsReader reader;
    std::string error;

    check(
        !reader.open(path, &error),
        "Truncated header length rejected"
    );

    std::remove(path.c_str());
}

static void test_invalid_json() {
    const std::string path = "build/test_safetensors_json.tmp";

    write_file(path, "{invalid-json", {});

    SafetensorsReader reader;
    std::string error;

    check(
        !reader.open(path, &error),
        "Invalid JSON header rejected"
    );

    std::remove(path.c_str());
}

static void test_out_of_file_offsets() {
    const std::string path = "build/test_safetensors_bounds.tmp";

    write_file(
        path,
        "{\"x\":{\"dtype\":\"F32\",\"shape\":[1],"
        "\"data_offsets\":[0,100]}}",
        {1, 2, 3, 4}
    );

    SafetensorsReader reader;
    std::string error;

    check(
        !reader.open(path, &error),
        "Out-of-file tensor offsets rejected"
    );

    std::remove(path.c_str());
}

static void test_overlapping_offsets() {
    const std::string path = "build/test_safetensors_overlap.tmp";

    write_file(
        path,
        "{\"a\":{\"dtype\":\"F32\",\"shape\":[2],"
        "\"data_offsets\":[0,8]},"
        "\"b\":{\"dtype\":\"F32\",\"shape\":[1],"
        "\"data_offsets\":[4,8]}}",
        {1, 2, 3, 4, 5, 6, 7, 8}
    );

    SafetensorsReader reader;
    std::string error;

    check(
        !reader.open(path, &error),
        "Overlapping tensor offsets rejected"
    );

    std::remove(path.c_str());
}

static void test_shape_size_mismatch() {
    const std::string path = "build/test_safetensors_size.tmp";

    write_file(
        path,
        "{\"x\":{\"dtype\":\"F32\",\"shape\":[2],"
        "\"data_offsets\":[0,4]}}",
        {1, 2, 3, 4}
    );

    SafetensorsReader reader;
    std::string error;

    check(
        !reader.open(path, &error),
        "Tensor byte size mismatch rejected"
    );

    std::remove(path.c_str());
}

static void test_unknown_dtype() {
    const std::string path = "build/test_safetensors_dtype.tmp";

    write_file(
        path,
        "{\"x\":{\"dtype\":\"UNKNOWN\",\"shape\":[1],"
        "\"data_offsets\":[0,4]}}",
        {1, 2, 3, 4}
    );

    SafetensorsReader reader;
    std::string error;

    check(
        !reader.open(path, &error),
        "Unknown dtype rejected"
    );

    std::remove(path.c_str());
}

static void test_invalid_shape() {
    const std::string path = "build/test_safetensors_shape.tmp";

    write_file(
        path,
        "{\"x\":{\"dtype\":\"F32\",\"shape\":[-1],"
        "\"data_offsets\":[0,0]}}",
        {}
    );

    SafetensorsReader reader;
    std::string error;

    check(
        !reader.open(path, &error),
        "Negative tensor dimension rejected"
    );

    std::remove(path.c_str());
}


static void test_negative_offset() {
    const std::string path = "build/test_safetensors_negative_offset.tmp";

    write_file(
        path,
        "{\"x\":{\"dtype\":\"F32\",\"shape\":[0],"
        "\"data_offsets\":[-1,0]}}",
        {}
    );

    SafetensorsReader reader;
    std::string error;

    check(
        !reader.open(path, &error),
        "Negative data offset rejected"
    );

    std::remove(path.c_str());
}

static void test_non_integer_metadata() {
    const std::string shape_path = "build/test_safetensors_fraction_shape.tmp";

    write_file(
        shape_path,
        "{\"x\":{\"dtype\":\"F32\",\"shape\":[1.0],"
        "\"data_offsets\":[0,4]}}",
        {1, 2, 3, 4}
    );

    SafetensorsReader shape_reader;
    std::string error;

    check(
        !shape_reader.open(shape_path, &error),
        "Fractional tensor dimension rejected"
    );

    std::remove(shape_path.c_str());

    const std::string offset_path = "build/test_safetensors_exponent_offset.tmp";

    write_file(
        offset_path,
        "{\"x\":{\"dtype\":\"F32\",\"shape\":[1],"
        "\"data_offsets\":[0e0,4]}}",
        {1, 2, 3, 4}
    );

    SafetensorsReader offset_reader;
    error.clear();

    check(
        !offset_reader.open(offset_path, &error),
        "Exponent-form data offset rejected"
    );

    std::remove(offset_path.c_str());
}

static void test_valid_scalar_and_zero_dimension() {
    const std::string path = "build/test_safetensors_scalar_zero.tmp";

    write_file(
        path,
        "{\"scalar\":{\"dtype\":\"F32\",\"shape\":[],"
        "\"data_offsets\":[0,4]},"
        "\"empty\":{\"dtype\":\"F32\",\"shape\":[0],"
        "\"data_offsets\":[4,4]}}",
        {1, 2, 3, 4}
    );

    SafetensorsReader reader;
    std::string error;

    bool opened = reader.open(path, &error);

    check(
        opened,
        "Scalar and zero-sized tensors accepted"
    );

    if (opened) {
        SafeTensorInfo scalar;
        SafeTensorInfo empty;

        check(
            reader.tensor_info("scalar", scalar) &&
            scalar.shape.empty() &&
            scalar.byte_size() == 4,
            "Scalar tensor metadata is correct"
        );

        check(
            reader.tensor_info("empty", empty) &&
            empty.shape.size() == 1 &&
            empty.shape[0] == 0 &&
            empty.byte_size() == 0,
            "Zero-sized tensor metadata is correct"
        );
    }

    std::remove(path.c_str());
}

static void test_missing_tensor_read() {
    const std::string path = "build/test_safetensors_missing.tmp";

    write_file(
        path,
        "{\"x\":{\"dtype\":\"F32\",\"shape\":[1],"
        "\"data_offsets\":[0,4]}}",
        {1, 2, 3, 4}
    );

    SafetensorsReader reader;
    std::string error;
    std::vector<uint8_t> bytes;

    bool opened = reader.open(path, &error);

    check(opened, "Open missing-tensor test fixture");

    check(
        opened &&
        !reader.read_tensor_bytes("not_found", bytes, &error),
        "Reading missing tensor rejected"
    );

    std::remove(path.c_str());
}

int main() {
    std::cout << "GeMind Safetensors Reader Tests\n";
    std::cout << "================================\n";

    test_valid_multiple_dtypes();
    test_truncated_header();
    test_invalid_json();
    test_out_of_file_offsets();
    test_overlapping_offsets();
    test_shape_size_mismatch();
    test_unknown_dtype();
    test_invalid_shape();
    test_negative_offset();
    test_non_integer_metadata();
    test_valid_scalar_and_zero_dimension();
    test_missing_tensor_read();

    std::cout << "\n================================\n";
    std::cout << "Passed: " << passed << "\n";
    std::cout << "Failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}
