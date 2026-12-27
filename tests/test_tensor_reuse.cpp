#include "tensor.h"
#include "memory_profiler.h"

#include <iostream>
#include <stdexcept>

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

int main() {
    try {
        using namespace nm;

        MemoryProfiler::reset();

        Tensor tensor({2, 2}, 1.0f);

        tensor.at(0) = 10.0f;
        tensor.at(1) = 20.0f;

        // Resize dengan jumlah elemen sama.
        tensor.resize_for_reuse({1, 4}, 0.0f);

        check(tensor.shape()[0] == 1, "Invalid resized rows");
        check(tensor.shape()[1] == 4, "Invalid resized columns");
        check(tensor.at(0) == 10.0f, "Existing data lost");
        check(tensor.at(1) == 20.0f, "Existing data lost");

        // Perbesar buffer.
        tensor.resize_for_reuse({3, 3}, 7.0f);

        check(tensor.numel() == 9, "Invalid expanded size");
        check(tensor.at(0) == 10.0f, "Existing data changed");
        check(tensor.at(1) == 20.0f, "Existing data changed");
        check(tensor.at(8) == 7.0f, "New elements not initialized");

        const size_t capacity = tensor.data_capacity();

        check(capacity >= 9, "Insufficient buffer capacity");

        // Kecilkan kemudian besarkan kembali.
        tensor.resize_for_reuse({2, 2}, 0.0f);
        tensor.resize_for_reuse({3, 3}, 5.0f);

        check(
            tensor.data_capacity() == capacity,
            "Buffer capacity changed during reuse"
        );

        check(tensor.at(0) == 10.0f, "Data preservation failed");
        check(tensor.at(8) == 5.0f, "Reused elements not initialized");

        // Pastikan ukuran memori logis benar.
        MemorySnapshot snapshot = MemoryProfiler::snapshot();

        check(
            snapshot.current_bytes == 9 * sizeof(float),
            "Memory profiler size mismatch"
        );

        // Ukuran nol dan shape tidak valid harus ditolak.
        bool invalid_failed = false;

        try {
            tensor.resize_for_reuse({0, 3});
        } catch (const std::invalid_argument&) {
            invalid_failed = true;
        }

        check(invalid_failed, "Invalid shape was accepted");

        check(tensor.numel() == 9, "Invalid resize changed tensor");

        std::cout << "Tensor Memory Reuse tests passed\n";
        return 0;

    } catch (const std::exception& error) {
        std::cerr << "Test failed: " << error.what() << '\n';
        return 1;
    }
}
