#ifndef GEMIND_CONTAINER_H
#define GEMIND_CONTAINER_H

#include <cstdint>
#include <string>
#include <vector>

namespace nm {

struct GemindSection {
    std::string name;
    uint16_t flags = 0;
    std::vector<uint8_t> data;
};

class GemindContainer {
public:
    static constexpr uint32_t FORMAT_VERSION = 1;
    static constexpr uint32_t MAX_SECTIONS = 256;
    static constexpr uint64_t MAX_FILE_SIZE =
        2ULL * 1024ULL * 1024ULL * 1024ULL;

    bool add_section(
        const std::string& name,
        const std::vector<uint8_t>& data,
        uint16_t flags = 0,
        std::string* error = nullptr
    );

    bool get_section(
        const std::string& name,
        std::vector<uint8_t>& data
    ) const;

    bool has_section(const std::string& name) const;

    const std::vector<GemindSection>& sections() const;

    bool save(
        const std::string& path,
        std::string* error = nullptr
    ) const;

    bool load(
        const std::string& path,
        std::string* error = nullptr
    );

private:
    std::vector<GemindSection> sections_;
};

}

#endif
