#include "gemind_container.h"

#include <algorithm>
#include <fstream>
#include <limits>
#include <set>
#include <utility>

namespace nm {
namespace {

constexpr char MAGIC[8] = {
    'G', 'E', 'M', 'F', 'I', 'L', 'E', '1'
};

constexpr uint64_t HEADER_SIZE = 32;
constexpr uint64_t DIRECTORY_ENTRY_SIZE = 24;
constexpr uint16_t MAX_NAME_LENGTH = 64;

void set_error(std::string* error, const std::string& message) {
    if (error) *error = message;
}

bool write_u16(std::ostream& out, uint16_t value) {
    for (unsigned i = 0; i < 2; ++i) {
        out.put(static_cast<char>((value >> (i * 8)) & 0xFF));
    }
    return out.good();
}

bool write_u32(std::ostream& out, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
        out.put(static_cast<char>((value >> (i * 8)) & 0xFF));
    }
    return out.good();
}

bool write_u64(std::ostream& out, uint64_t value) {
    for (unsigned i = 0; i < 8; ++i) {
        out.put(static_cast<char>((value >> (i * 8)) & 0xFF));
    }
    return out.good();
}

bool read_u16(const std::vector<uint8_t>& b, size_t& p, uint16_t& v) {
    if (p > b.size() || b.size() - p < 2) return false;
    v = static_cast<uint16_t>(b[p]) |
        (static_cast<uint16_t>(b[p + 1]) << 8);
    p += 2;
    return true;
}

bool read_u32(const std::vector<uint8_t>& b, size_t& p, uint32_t& v) {
    if (p > b.size() || b.size() - p < 4) return false;
    v = 0;
    for (unsigned i = 0; i < 4; ++i) {
        v |= static_cast<uint32_t>(b[p++]) << (i * 8);
    }
    return true;
}

bool read_u64(const std::vector<uint8_t>& b, size_t& p, uint64_t& v) {
    if (p > b.size() || b.size() - p < 8) return false;
    v = 0;
    for (unsigned i = 0; i < 8; ++i) {
        v |= static_cast<uint64_t>(b[p++]) << (i * 8);
    }
    return true;
}

uint32_t crc32(const uint8_t* data, size_t size) {
    uint32_t crc = 0xFFFFFFFFU;

    for (size_t i = 0; i < size; ++i) {
        crc ^= data[i];

        for (unsigned bit = 0; bit < 8; ++bit) {
            const uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }

    return ~crc;
}

bool valid_name(const std::string& name) {
    if (name.empty() || name.size() > MAX_NAME_LENGTH) return false;

    for (unsigned char c : name) {
        if (c < 33 || c > 126 || c == '/') return false;
    }

    return true;
}

struct DirectoryEntry {
    std::string name;
    uint16_t flags = 0;
    uint64_t offset = 0;
    uint64_t size = 0;
    uint32_t checksum = 0;
};

} // namespace

bool GemindContainer::add_section(
    const std::string& name,
    const std::vector<uint8_t>& data,
    uint16_t flags,
    std::string* error
) {
    if (!valid_name(name)) {
        set_error(error, "Invalid section name");
        return false;
    }

    if (has_section(name)) {
        set_error(error, "Duplicate section name: " + name);
        return false;
    }

    if (sections_.size() >= MAX_SECTIONS) {
        set_error(error, "Maximum section count exceeded");
        return false;
    }

    sections_.push_back({name, flags, data});

    if (error) error->clear();
    return true;
}

bool GemindContainer::get_section(
    const std::string& name,
    std::vector<uint8_t>& data
) const {
    for (const auto& section : sections_) {
        if (section.name == name) {
            data = section.data;
            return true;
        }
    }

    return false;
}

bool GemindContainer::has_section(const std::string& name) const {
    for (const auto& section : sections_) {
        if (section.name == name) return true;
    }

    return false;
}

const std::vector<GemindSection>& GemindContainer::sections() const {
    return sections_;
}

bool GemindContainer::save(
    const std::string& path,
    std::string* error
) const {
    if (sections_.empty() || sections_.size() > MAX_SECTIONS) {
        set_error(error, "Invalid section count");
        return false;
    }

    uint64_t directory_size = 0;
    uint64_t data_size = 0;
    std::set<std::string> names;

    for (const auto& section : sections_) {
        if (!valid_name(section.name) ||
            !names.insert(section.name).second) {
            set_error(error, "Invalid or duplicate section name");
            return false;
        }

        if (section.data.size() > MAX_FILE_SIZE - data_size) {
            set_error(error, "Container data exceeds size limit");
            return false;
        }

        data_size += section.data.size();
        directory_size += DIRECTORY_ENTRY_SIZE + section.name.size();
    }

    if (directory_size > MAX_FILE_SIZE - HEADER_SIZE ||
        data_size > MAX_FILE_SIZE - HEADER_SIZE - directory_size) {
        set_error(error, "Container exceeds maximum file size");
        return false;
    }

    const uint64_t data_start = HEADER_SIZE + directory_size;
    const uint64_t file_size = data_start + data_size;

    std::vector<DirectoryEntry> entries;
    entries.reserve(sections_.size());

    uint64_t next_offset = data_start;

    for (const auto& section : sections_) {
        DirectoryEntry entry;
        entry.name = section.name;
        entry.flags = section.flags;
        entry.offset = next_offset;
        entry.size = section.data.size();
        entry.checksum = crc32(
            section.data.data(),
            section.data.size()
        );

        entries.push_back(entry);
        next_offset += entry.size;
    }

    std::ofstream out(path, std::ios::binary | std::ios::trunc);

    if (!out.is_open()) {
        set_error(error, "Cannot open container for writing");
        return false;
    }

    out.write(MAGIC, sizeof(MAGIC));

    bool ok =
        write_u32(out, FORMAT_VERSION) &&
        write_u32(out, static_cast<uint32_t>(entries.size())) &&
        write_u64(out, HEADER_SIZE) &&
        write_u64(out, file_size);

    if (!ok) {
        set_error(error, "Failed writing container header");
        return false;
    }

    for (const auto& entry : entries) {
        ok =
            write_u16(out, static_cast<uint16_t>(entry.name.size())) &&
            write_u16(out, entry.flags) &&
            write_u64(out, entry.offset) &&
            write_u64(out, entry.size) &&
            write_u32(out, entry.checksum);

        if (!ok) {
            set_error(error, "Failed writing section directory");
            return false;
        }

        out.write(
            entry.name.data(),
            static_cast<std::streamsize>(entry.name.size())
        );

        if (!out.good()) {
            set_error(error, "Failed writing section name");
            return false;
        }
    }

    for (const auto& section : sections_) {
        if (!section.data.empty()) {
            out.write(
                reinterpret_cast<const char*>(section.data.data()),
                static_cast<std::streamsize>(section.data.size())
            );
        }

        if (!out.good()) {
            set_error(error, "Failed writing section data");
            return false;
        }
    }

    out.flush();

    if (!out.good()) {
        set_error(error, "Container write failed");
        return false;
    }

    if (error) error->clear();
    return true;
}

bool GemindContainer::load(
    const std::string& path,
    std::string* error
) {
    std::ifstream in(path, std::ios::binary);

    if (!in.is_open()) {
        set_error(error, "Cannot open container");
        return false;
    }

    in.seekg(0, std::ios::end);
    const std::streampos end = in.tellg();

    if (end < 0 ||
        static_cast<uint64_t>(end) > MAX_FILE_SIZE ||
        static_cast<uint64_t>(end) < HEADER_SIZE) {
        set_error(error, "Invalid container file size");
        return false;
    }

    const size_t file_size = static_cast<size_t>(end);
    std::vector<uint8_t> bytes(file_size);

    in.seekg(0, std::ios::beg);
    in.read(
        reinterpret_cast<char*>(bytes.data()),
        static_cast<std::streamsize>(bytes.size())
    );

    if (!in.good()) {
        set_error(error, "Failed reading container");
        return false;
    }

    if (!std::equal(MAGIC, MAGIC + sizeof(MAGIC), bytes.begin())) {
        set_error(error, "Invalid GeMind container magic");
        return false;
    }

    size_t position = 8;
    uint32_t version = 0;
    uint32_t count = 0;
    uint64_t directory_offset = 0;
    uint64_t declared_size = 0;

    if (!read_u32(bytes, position, version) ||
        !read_u32(bytes, position, count) ||
        !read_u64(bytes, position, directory_offset) ||
        !read_u64(bytes, position, declared_size)) {
        set_error(error, "Truncated container header");
        return false;
    }

    if (version != FORMAT_VERSION ||
        count == 0 ||
        count > MAX_SECTIONS ||
        directory_offset != HEADER_SIZE ||
        declared_size != file_size) {
        set_error(error, "Unsupported or invalid container header");
        return false;
    }

    std::vector<DirectoryEntry> entries;
    entries.reserve(count);

    std::set<std::string> names;

    for (uint32_t i = 0; i < count; ++i) {
        DirectoryEntry entry;
        uint16_t name_length = 0;

        if (!read_u16(bytes, position, name_length) ||
            !read_u16(bytes, position, entry.flags) ||
            !read_u64(bytes, position, entry.offset) ||
            !read_u64(bytes, position, entry.size) ||
            !read_u32(bytes, position, entry.checksum)) {
            set_error(error, "Truncated section directory");
            return false;
        }

        if (name_length == 0 ||
            name_length > MAX_NAME_LENGTH ||
            position > bytes.size() ||
            bytes.size() - position < name_length) {
            set_error(error, "Invalid section name length");
            return false;
        }

        entry.name.assign(
            reinterpret_cast<const char*>(bytes.data() + position),
            name_length
        );
        position += name_length;

        if (!valid_name(entry.name) ||
            !names.insert(entry.name).second) {
            set_error(error, "Invalid or duplicate section name");
            return false;
        }

        entries.push_back(std::move(entry));
    }

    const uint64_t directory_end = position;

    std::vector<std::pair<uint64_t, uint64_t>> ranges;
    ranges.reserve(entries.size());

    for (const auto& entry : entries) {
        if (entry.offset < directory_end ||
            entry.offset > declared_size ||
            entry.size > declared_size - entry.offset) {
            set_error(error, "Section points outside container");
            return false;
        }

        ranges.push_back({
            entry.offset,
            entry.offset + entry.size
        });
    }

    std::sort(ranges.begin(), ranges.end());

    uint64_t previous_end = directory_end;

    for (const auto& range : ranges) {
        if (range.first < previous_end) {
            set_error(error, "Overlapping section data");
            return false;
        }

        previous_end = range.second;
    }

    if (previous_end != declared_size) {
        set_error(error, "Container has gaps or trailing data");
        return false;
    }

    std::vector<GemindSection> loaded;
    loaded.reserve(entries.size());

    for (const auto& entry : entries) {
        const size_t offset = static_cast<size_t>(entry.offset);
        const size_t size = static_cast<size_t>(entry.size);

        const uint8_t* data = bytes.data() + offset;

        if (crc32(data, size) != entry.checksum) {
            set_error(error, "Section checksum mismatch: " + entry.name);
            return false;
        }

        GemindSection section;
        section.name = entry.name;
        section.flags = entry.flags;
        section.data.assign(data, data + size);
        loaded.push_back(std::move(section));
    }

    sections_ = std::move(loaded);

    if (error) error->clear();
    return true;
}

} // namespace nm
