#include "memory_pool.h"

#include <new>
#include <stdexcept>

namespace nm {

MemoryPool::~MemoryPool() {
    release_all();
}

void* MemoryPool::allocate(size_t bytes) {
    if (bytes == 0) {
        return nullptr;
    }

    ++allocation_requests_;

    // Best-fit: gunakan blok kosong terkecil yang masih cukup.
    size_t best_index = blocks_.size();
    size_t best_capacity = static_cast<size_t>(-1);

    for (size_t i = 0; i < blocks_.size(); ++i) {
        const Block& block = blocks_[i];

        if (!block.in_use &&
            block.capacity >= bytes &&
            block.capacity < best_capacity) {
            best_index = i;
            best_capacity = block.capacity;
        }
    }

    if (best_index != blocks_.size()) {
        Block& block = blocks_[best_index];

        block.in_use = true;
        block.requested = bytes;

        in_use_bytes_ += bytes;
        ++reuse_count_;

        if (in_use_bytes_ > peak_in_use_bytes_) {
            peak_in_use_bytes_ = in_use_bytes_;
        }

        return block.pointer;
    }

    // Tidak ada blok yang cocok: alokasi baru.
    void* pointer = ::operator new(bytes);

    try {
        blocks_.push_back({
            pointer,
            bytes,
            bytes,
            true
        });
    } catch (...) {
        ::operator delete(pointer);
        throw;
    }

    reserved_bytes_ += bytes;
    in_use_bytes_ += bytes;

    if (in_use_bytes_ > peak_in_use_bytes_) {
        peak_in_use_bytes_ = in_use_bytes_;
    }

    return pointer;
}

void MemoryPool::deallocate(void* pointer) {
    if (pointer == nullptr) {
        return;
    }

    for (Block& block : blocks_) {
        if (block.pointer == pointer) {
            if (!block.in_use) {
                throw std::invalid_argument(
                    "MemoryPool double deallocation"
                );
            }

            block.in_use = false;
            in_use_bytes_ -= block.requested;
            block.requested = 0;

            return;
        }
    }

    throw std::invalid_argument(
        "MemoryPool pointer not owned by pool"
    );
}

void MemoryPool::clear() {
    if (in_use_bytes_ != 0) {
        throw std::logic_error(
            "Cannot clear MemoryPool with active allocations"
        );
    }

    release_all();

    reserved_bytes_ = 0;
    in_use_bytes_ = 0;
    peak_in_use_bytes_ = 0;
    allocation_requests_ = 0;
    reuse_count_ = 0;
}

MemoryPoolStats MemoryPool::stats() const {
    MemoryPoolStats result;

    result.reserved_bytes = reserved_bytes_;
    result.in_use_bytes = in_use_bytes_;
    result.peak_in_use_bytes = peak_in_use_bytes_;
    result.block_count = blocks_.size();
    result.allocation_requests = allocation_requests_;
    result.reuse_count = reuse_count_;

    return result;
}

void MemoryPool::release_all() noexcept {
    for (Block& block : blocks_) {
        ::operator delete(block.pointer);
        block.pointer = nullptr;
    }

    blocks_.clear();
}

}
