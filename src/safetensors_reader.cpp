#include "safetensors_reader.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <limits>
#include <utility>

namespace nm {
namespace {

void set_error(std::string* error, const std::string& message) {
    if (error) {
        *error = message;
    }
}

struct JsonValue {
    enum class Type {
        Null,
        Boolean,
        Number,
        String,
        Array,
        Object
    };

    Type type = Type::Null;
    std::string string_value;
    uint64_t number_value = 0;
    bool integer = false;
    bool nonnegative_integer = false;
    std::vector<JsonValue> array_value;
    std::unordered_map<std::string, JsonValue> object_value;
};

class JsonParser {
public:
    explicit JsonParser(const std::string& input)
        : input_(input) {}

    bool parse(JsonValue& result) {
        skip_space();

        if (!parse_value(result, 0)) {
            return false;
        }

        skip_space();
        return position_ == input_.size();
    }

private:
    const std::string& input_;
    size_t position_ = 0;

    void skip_space() {
        while (position_ < input_.size() &&
               (input_[position_] == ' ' ||
                input_[position_] == '\n' ||
                input_[position_] == '\r' ||
                input_[position_] == '\t')) {
            ++position_;
        }
    }

    bool consume(char c) {
        skip_space();

        if (position_ >= input_.size() ||
            input_[position_] != c) {
            return false;
        }

        ++position_;
        return true;
    }

    static void append_utf8(
        std::string& output,
        uint32_t codepoint
    ) {
        if (codepoint <= 0x7F) {
            output.push_back(static_cast<char>(codepoint));
        } else if (codepoint <= 0x7FF) {
            output.push_back(
                static_cast<char>(0xC0 | (codepoint >> 6))
            );
            output.push_back(
                static_cast<char>(0x80 | (codepoint & 0x3F))
            );
        } else if (codepoint <= 0xFFFF) {
            output.push_back(
                static_cast<char>(0xE0 | (codepoint >> 12))
            );
            output.push_back(
                static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F))
            );
            output.push_back(
                static_cast<char>(0x80 | (codepoint & 0x3F))
            );
        } else {
            output.push_back(
                static_cast<char>(0xF0 | (codepoint >> 18))
            );
            output.push_back(
                static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F))
            );
            output.push_back(
                static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F))
            );
            output.push_back(
                static_cast<char>(0x80 | (codepoint & 0x3F))
            );
        }
    }

    bool parse_hex4(uint32_t& value) {
        if (position_ + 4 > input_.size()) {
            return false;
        }

        value = 0;

        for (int i = 0; i < 4; ++i) {
            char c = input_[position_++];
            value <<= 4;

            if (c >= '0' && c <= '9') {
                value |= static_cast<uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                value |= static_cast<uint32_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                value |= static_cast<uint32_t>(c - 'A' + 10);
            } else {
                return false;
            }
        }

        return true;
    }

    bool parse_string(std::string& output) {
        if (!consume('"')) {
            return false;
        }

        output.clear();

        while (position_ < input_.size()) {
            unsigned char c =
                static_cast<unsigned char>(input_[position_++]);

            if (c == '"') {
                return true;
            }

            if (c < 0x20) {
                return false;
            }

            if (c != '\\') {
                output.push_back(static_cast<char>(c));
                continue;
            }

            if (position_ >= input_.size()) {
                return false;
            }

            char escaped = input_[position_++];

            switch (escaped) {
                case '"': output.push_back('"'); break;
                case '\\': output.push_back('\\'); break;
                case '/': output.push_back('/'); break;
                case 'b': output.push_back('\b'); break;
                case 'f': output.push_back('\f'); break;
                case 'n': output.push_back('\n'); break;
                case 'r': output.push_back('\r'); break;
                case 't': output.push_back('\t'); break;

                case 'u': {
                    uint32_t codepoint = 0;

                    if (!parse_hex4(codepoint)) {
                        return false;
                    }

                    if (codepoint >= 0xD800 &&
                        codepoint <= 0xDBFF) {
                        if (position_ + 2 > input_.size() ||
                            input_[position_] != '\\' ||
                            input_[position_ + 1] != 'u') {
                            return false;
                        }

                        position_ += 2;

                        uint32_t low = 0;
                        if (!parse_hex4(low) ||
                            low < 0xDC00 ||
                            low > 0xDFFF) {
                            return false;
                        }

                        codepoint =
                            0x10000 +
                            ((codepoint - 0xD800) << 10) +
                            (low - 0xDC00);
                    } else if (codepoint >= 0xDC00 &&
                               codepoint <= 0xDFFF) {
                        return false;
                    }

                    append_utf8(output, codepoint);
                    break;
                }

                default:
                    return false;
            }
        }

        return false;
    }

    bool parse_number(JsonValue& value) {
        skip_space();

        size_t start = position_;
        bool negative = false;

        if (position_ < input_.size() &&
            input_[position_] == '-') {
            negative = true;
            ++position_;
        }

        if (position_ >= input_.size() ||
            !std::isdigit(
                static_cast<unsigned char>(input_[position_])
            )) {
            return false;
        }

        if (input_[position_] == '0') {
            ++position_;
        } else {
            while (position_ < input_.size() &&
                   std::isdigit(
                       static_cast<unsigned char>(input_[position_])
                   )) {
                ++position_;
            }
        }

        bool integer = true;

        if (position_ < input_.size() &&
            input_[position_] == '.') {
            integer = false;
            ++position_;

            size_t digits = position_;

            while (position_ < input_.size() &&
                   std::isdigit(
                       static_cast<unsigned char>(input_[position_])
                   )) {
                ++position_;
            }

            if (digits == position_) {
                return false;
            }
        }

        if (position_ < input_.size() &&
            (input_[position_] == 'e' ||
             input_[position_] == 'E')) {
            integer = false;
            ++position_;

            if (position_ < input_.size() &&
                (input_[position_] == '+' ||
                 input_[position_] == '-')) {
                ++position_;
            }

            size_t digits = position_;

            while (position_ < input_.size() &&
                   std::isdigit(
                       static_cast<unsigned char>(input_[position_])
                   )) {
                ++position_;
            }

            if (digits == position_) {
                return false;
            }
        }

        value.type = JsonValue::Type::Number;
        value.integer = integer;
        value.nonnegative_integer = false;
        value.number_value = 0;

        if (!integer || negative) {
            return true;
        }

        uint64_t number = 0;

        for (size_t i = start; i < position_; ++i) {
            unsigned digit =
                static_cast<unsigned>(input_[i] - '0');

            if (number >
                (std::numeric_limits<uint64_t>::max() - digit) / 10) {
                return false;
            }

            number = number * 10 + digit;
        }

        value.number_value = number;
        value.nonnegative_integer = true;
        return true;
    }

    bool parse_value(JsonValue& value, unsigned depth) {
        if (depth > 64) {
            return false;
        }

        skip_space();

        if (position_ >= input_.size()) {
            return false;
        }

        char c = input_[position_];

        if (c == '"') {
            value.type = JsonValue::Type::String;
            return parse_string(value.string_value);
        }

        if (c == '{') {
            ++position_;
            value.type = JsonValue::Type::Object;
            skip_space();

            if (consume('}')) {
                return true;
            }

            while (true) {
                std::string key;

                if (!parse_string(key) || !consume(':')) {
                    return false;
                }

                JsonValue child;

                if (!parse_value(child, depth + 1)) {
                    return false;
                }

                if (!value.object_value.emplace(
                        key, std::move(child)).second) {
                    return false;
                }

                skip_space();

                if (consume('}')) {
                    return true;
                }

                if (!consume(',')) {
                    return false;
                }
            }
        }

        if (c == '[') {
            ++position_;
            value.type = JsonValue::Type::Array;
            skip_space();

            if (consume(']')) {
                return true;
            }

            while (true) {
                JsonValue child;

                if (!parse_value(child, depth + 1)) {
                    return false;
                }

                value.array_value.push_back(std::move(child));

                if (consume(']')) {
                    return true;
                }

                if (!consume(',')) {
                    return false;
                }
            }
        }

        if (c == 't' && input_.compare(position_, 4, "true") == 0) {
            position_ += 4;
            value.type = JsonValue::Type::Boolean;
            return true;
        }

        if (c == 'f' && input_.compare(position_, 5, "false") == 0) {
            position_ += 5;
            value.type = JsonValue::Type::Boolean;
            return true;
        }

        if (c == 'n' && input_.compare(position_, 4, "null") == 0) {
            position_ += 4;
            value.type = JsonValue::Type::Null;
            return true;
        }

        return parse_number(value);
    }
};

bool get_required(
    const JsonValue& object,
    const std::string& key,
    const JsonValue*& result
) {
    if (object.type != JsonValue::Type::Object) {
        return false;
    }

    auto it = object.object_value.find(key);

    if (it == object.object_value.end()) {
        return false;
    }

    result = &it->second;
    return true;
}

bool dtype_size(const std::string& dtype, uint64_t& size) {
    if (dtype == "F32" || dtype == "I32" || dtype == "U32") {
        size = 4;
        return true;
    }

    if (dtype == "F16" || dtype == "BF16" ||
        dtype == "I16" || dtype == "U16") {
        size = 2;
        return true;
    }

    if (dtype == "BOOL" || dtype == "I8" ||
        dtype == "U8" || dtype == "F8_E4M3" ||
        dtype == "F8_E5M2") {
        size = 1;
        return true;
    }

    if (dtype == "I64" || dtype == "U64" ||
        dtype == "F64") {
        size = 8;
        return true;
    }

    return false;
}

bool tensor_byte_size(
    const std::vector<size_t>& shape,
    uint64_t element_size,
    uint64_t& result
) {
    uint64_t count = 1;

    for (size_t dimension : shape) {
        if (dimension == 0) {
            count = 0;
            break;
        }

        if (dimension >
            std::numeric_limits<uint64_t>::max() / count) {
            return false;
        }

        count *= static_cast<uint64_t>(dimension);
    }

    if (count != 0 &&
        element_size >
        std::numeric_limits<uint64_t>::max() / count) {
        return false;
    }

    result = count * element_size;
    return true;
}

struct Range {
    uint64_t begin;
    uint64_t end;
    std::string name;
};

}

bool SafetensorsReader::open(
    const std::string& path,
    std::string* error
) {
    path_.clear();
    data_start_ = 0;
    data_size_ = 0;
    tensors_.clear();

    std::ifstream file(path, std::ios::binary);

    if (!file) {
        set_error(error, "Cannot open Safetensors file");
        return false;
    }

    file.seekg(0, std::ios::end);
    std::streamoff file_size = file.tellg();

    if (file_size < 8) {
        set_error(error, "Safetensors file is truncated");
        return false;
    }

    file.seekg(0, std::ios::beg);

    uint8_t length_bytes[8] = {};

    file.read(
        reinterpret_cast<char*>(length_bytes),
        sizeof(length_bytes)
    );

    if (!file) {
        set_error(error, "Cannot read Safetensors header length");
        return false;
    }

    uint64_t header_size = 0;

    for (unsigned i = 0; i < 8; ++i) {
        header_size |=
            static_cast<uint64_t>(length_bytes[i]) << (i * 8);
    }

    if (header_size == 0 ||
        header_size > MAX_HEADER_SIZE ||
        header_size >
            static_cast<uint64_t>(file_size - 8)) {
        set_error(error, "Invalid Safetensors header size");
        return false;
    }

    std::string header(
        static_cast<size_t>(header_size),
        '\0'
    );

    file.read(
        &header[0],
        static_cast<std::streamsize>(header.size())
    );

    if (!file) {
        set_error(error, "Truncated Safetensors JSON header");
        return false;
    }

    JsonValue root;
    JsonParser parser(header);

    if (!parser.parse(root) ||
        root.type != JsonValue::Type::Object) {
        set_error(error, "Invalid Safetensors JSON header");
        return false;
    }

    uint64_t data_size =
        static_cast<uint64_t>(file_size - 8) - header_size;

    std::unordered_map<std::string, SafeTensorInfo> parsed;
    std::vector<Range> ranges;

    for (const auto& entry : root.object_value) {
        if (entry.first == "__metadata__") {
            if (entry.second.type != JsonValue::Type::Object) {
                set_error(error, "Invalid Safetensors metadata");
                return false;
            }
            continue;
        }

        const JsonValue& tensor = entry.second;

        const JsonValue* dtype_value = nullptr;
        const JsonValue* shape_value = nullptr;
        const JsonValue* offsets_value = nullptr;

        if (!get_required(tensor, "dtype", dtype_value) ||
            !get_required(tensor, "shape", shape_value) ||
            !get_required(tensor, "data_offsets", offsets_value)) {
            set_error(error, "Tensor entry missing required fields");
            return false;
        }

        if (dtype_value->type != JsonValue::Type::String ||
            shape_value->type != JsonValue::Type::Array ||
            offsets_value->type != JsonValue::Type::Array ||
            offsets_value->array_value.size() != 2) {
            set_error(error, "Invalid tensor metadata types");
            return false;
        }

        uint64_t element_size = 0;

        if (!dtype_size(dtype_value->string_value, element_size)) {
            set_error(
                error,
                "Unsupported Safetensors dtype: " +
                    dtype_value->string_value
            );
            return false;
        }

        SafeTensorInfo info;
        info.name = entry.first;
        info.dtype = dtype_value->string_value;

        for (const JsonValue& dimension : shape_value->array_value) {
            if (dimension.type != JsonValue::Type::Number ||
                !dimension.integer ||
                !dimension.nonnegative_integer ||
                dimension.number_value >
                    static_cast<uint64_t>(
                        std::numeric_limits<size_t>::max()
                    )) {
                set_error(error, "Invalid tensor shape dimension");
                return false;
            }

            info.shape.push_back(
                static_cast<size_t>(dimension.number_value)
            );
        }

        const JsonValue& begin = offsets_value->array_value[0];
        const JsonValue& end = offsets_value->array_value[1];

        if (begin.type != JsonValue::Type::Number ||
            end.type != JsonValue::Type::Number ||
            !begin.integer || !end.integer ||
            !begin.nonnegative_integer ||
            !end.nonnegative_integer ||
            begin.number_value > end.number_value ||
            end.number_value > data_size) {
            set_error(error, "Invalid tensor data offsets");
            return false;
        }

        info.data_begin = begin.number_value;
        info.data_end = end.number_value;

        uint64_t expected_size = 0;

        if (!tensor_byte_size(
                info.shape,
                element_size,
                expected_size)) {
            set_error(error, "Tensor shape size overflow");
            return false;
        }

        if (info.byte_size() != expected_size) {
            set_error(
                error,
                "Tensor payload size does not match shape and dtype"
            );
            return false;
        }

        ranges.push_back({
            info.data_begin,
            info.data_end,
            info.name
        });

        if (!parsed.emplace(info.name, info).second) {
            set_error(error, "Duplicate tensor name");
            return false;
        }
    }

    if (parsed.empty()) {
        set_error(error, "Safetensors file contains no tensors");
        return false;
    }

    std::sort(
        ranges.begin(),
        ranges.end(),
        [](const Range& a, const Range& b) {
            if (a.begin != b.begin) {
                return a.begin < b.begin;
            }
            return a.end < b.end;
        }
    );

    for (size_t i = 1; i < ranges.size(); ++i) {
        if (ranges[i].begin < ranges[i - 1].end) {
            set_error(error, "Overlapping Safetensors tensor offsets");
            return false;
        }
    }

    path_ = path;
    data_start_ = 8 + header_size;
    data_size_ = data_size;
    tensors_ = std::move(parsed);

    if (error) {
        error->clear();
    }

    return true;
}

bool SafetensorsReader::has_tensor(
    const std::string& name
) const {
    return tensors_.find(name) != tensors_.end();
}

bool SafetensorsReader::tensor_info(
    const std::string& name,
    SafeTensorInfo& info
) const {
    auto it = tensors_.find(name);

    if (it == tensors_.end()) {
        return false;
    }

    info = it->second;
    return true;
}

bool SafetensorsReader::read_tensor_bytes(
    const std::string& name,
    std::vector<uint8_t>& output,
    std::string* error
) const {
    output.clear();

    auto it = tensors_.find(name);

    if (it == tensors_.end()) {
        set_error(error, "Tensor not found: " + name);
        return false;
    }

    const SafeTensorInfo& info = it->second;
    uint64_t size = info.byte_size();

    if (size >
        static_cast<uint64_t>(
            std::numeric_limits<size_t>::max()
        ) ||
        size >
        static_cast<uint64_t>(
            std::numeric_limits<std::streamsize>::max()
        )) {
        set_error(error, "Tensor payload is too large for this platform");
        return false;
    }

    std::ifstream file(path_, std::ios::binary);

    if (!file) {
        set_error(error, "Cannot reopen Safetensors file");
        return false;
    }

    uint64_t absolute_offset = data_start_ + info.data_begin;

    if (absolute_offset >
        static_cast<uint64_t>(
            std::numeric_limits<std::streamoff>::max()
        )) {
        set_error(error, "Tensor file offset exceeds platform limit");
        return false;
    }

    file.seekg(
        static_cast<std::streamoff>(absolute_offset),
        std::ios::beg
    );

    if (!file) {
        set_error(error, "Cannot seek to tensor payload");
        return false;
    }

    output.resize(static_cast<size_t>(size));

    if (size != 0) {
        file.read(
            reinterpret_cast<char*>(output.data()),
            static_cast<std::streamsize>(size)
        );

        if (!file) {
            output.clear();
            set_error(error, "Cannot read complete tensor payload");
            return false;
        }
    }

    if (error) {
        error->clear();
    }

    return true;
}

}
