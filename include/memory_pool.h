#ifndef NANOMIND_MEMORY_POOL_H
#define NANOMIND_MEMORY_POOL_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace nm {

struct MemoryPoolStats {
    size_t reserved_bytes = 0;
    size_t in_use_bytes = 0;
    size_t peak_in_use_bytes = 0;
    size_t block_count = 0;
    uint64_t allocation_requests = 0;
    uint64_t reuse_count = 0;
};

class MemoryPool {
public:
    MemoryPool() = default;
    ~MemoryPool();

    MemoryPool(const MemoryPool&) = delete;
    MemoryPool& operator=(const MemoryPool&) = delete;

    void* allocate(size_t bytes);
    void deallocate(void* pointer);

    void clear();

    MemoryPoolStats stats() const;

private:
    struct Block {
        void* pointer = nullptr;
        size_t capacity = 0;
        size_t requested = 0;
        bool in_use = false;
    };

    std::vector<Block> blocks_;

    size_t reserved_bytes_ = 0;
    size_t in_use_bytes_ = 0;
    size_t peak_in_use_bytes_ = 0;

    uint64_t allocation_requests_ = 0;
    uint64_t reuse_count_ = 0;

    void release_all() noexcept;
};

}

#endif
