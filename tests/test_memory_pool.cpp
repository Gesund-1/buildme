#include "memory_pool.h"

#include <iostream>
#include <stdexcept>
#include <cstdint>

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

int main() {
    try {
        using namespace nm;

        MemoryPool pool;

        // Alokasi pertama.
        void* first = pool.allocate(64);

        check(first != nullptr, "Allocation failed");

        MemoryPoolStats s = pool.stats();

        check(s.reserved_bytes == 64, "Reserved bytes incorrect");
        check(s.in_use_bytes == 64, "In-use bytes incorrect");
        check(s.block_count == 1, "Block count incorrect");

        // Uji kemampuan menulis ke buffer.
        uint8_t* bytes = static_cast<uint8_t*>(first);
        bytes[0] = 42;
        bytes[63] = 99;

        check(bytes[0] == 42, "Memory write failed");
        check(bytes[63] == 99, "Memory boundary write failed");

        // Kembalikan blok ke pool.
        pool.deallocate(first);

        s = pool.stats();

        check(s.in_use_bytes == 0, "Deallocation failed");
        check(s.reserved_bytes == 64, "Block should remain reserved");

        // Permintaan lebih kecil harus memakai blok lama.
        void* second = pool.allocate(32);

        check(second == first, "Existing block was not reused");

        s = pool.stats();

        check(s.reserved_bytes == 64, "Unexpected new allocation");
        check(s.in_use_bytes == 32, "Reused size incorrect");
        check(s.reuse_count == 1, "Reuse counter incorrect");
        check(s.allocation_requests == 2, "Request counter incorrect");

        pool.deallocate(second);

        // Alokasi ukuran berbeda.
        void* third = pool.allocate(128);

        check(third != nullptr, "Second block allocation failed");

        s = pool.stats();

        check(s.reserved_bytes == 192, "Total reserved bytes incorrect");
        check(s.in_use_bytes == 128, "Active bytes incorrect");
        check(s.block_count == 2, "Block count incorrect");
        check(s.peak_in_use_bytes == 128, "Peak memory incorrect");

        // Clear harus menolak blok yang masih digunakan.
        bool active_failed = false;

        try {
            pool.clear();
        } catch (const std::logic_error&) {
            active_failed = true;
        }

        check(active_failed, "Clear accepted active allocations");

        pool.deallocate(third);

        // Uji double free.
        bool double_free_failed = false;

        try {
            pool.deallocate(third);
        } catch (const std::invalid_argument&) {
            double_free_failed = true;
        }

        check(double_free_failed, "Double free was accepted");

        // Uji pointer yang bukan milik pool.
        int external_value = 10;

        bool invalid_pointer_failed = false;

        try {
            pool.deallocate(&external_value);
        } catch (const std::invalid_argument&) {
            invalid_pointer_failed = true;
        }

        check(
            invalid_pointer_failed,
            "External pointer was accepted"
        );

        // Semua blok sudah bebas, sekarang clear berhasil.
        pool.clear();

        s = pool.stats();

        check(s.reserved_bytes == 0, "Clear did not release memory");
        check(s.in_use_bytes == 0, "Memory still active after clear");
        check(s.block_count == 0, "Blocks remain after clear");
        check(s.allocation_requests == 0, "Counters not reset");

        check(pool.allocate(0) == nullptr, "Zero allocation should return null");

        std::cout << "Memory Pool tests passed\n";
        return 0;

    } catch (const std::exception& error) {
        std::cerr << "Test failed: " << error.what() << '\n';
        return 1;
    }
}
