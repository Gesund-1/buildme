GeMind INT8 / INT4 Inference

GeMind supports mixed FP32, INT8, and INT4 model files with direct quantized matrix operations.

Quantized inference operates directly on packed weights without expanding the entire quantized model into FP32 tensors.

1. Convert an FP32 model

Build the portable version:

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DNANOMIND_ENABLE_NEON=OFF
cmake --build build -j1

Build the ARM NEON version:

cmake -S . -B build-neon -DCMAKE_BUILD_TYPE=Release -DNANOMIND_ENABLE_NEON=ON
cmake --build build-neon -j1

Convert an existing version-1 ".nm" model:

./build/gemind_quantize model.nm model-int8.nmqm 8
./build/gemind_quantize model.nm model-int4.nmqm 4

For the NEON build, use:

./build-neon/gemind_quantize model.nm model-int8.nmqm 8
./build-neon/gemind_quantize model.nm model-int4.nmqm 4

The converter:

- Keeps one-dimensional normalization weights in FP32.
- Quantizes two-dimensional matrices.
- Uses per-tensor symmetric quantization.
- Stores INT4 values as two signed nibbles per byte.

2. Load and run a quantized model

#include "model_runner.h"

#include <string>
#include <vector>

nm::ModelRunner runner;
std::string error;

if (!runner.load_quantized("model-int8.nmqm", &error)) {
    // Handle error.
}

std::vector<float> logits;

if (!runner.forward({1, 2, 3}, logits, &error)) {
    // Handle error.
}

nm::ModelRunnerState state;

if (!runner.create_state(state, &error)) {
    // Handle error.
}

if (!runner.forward_cached({1, 2}, state, logits, &error)) {
    // Handle error.
}

The existing "load()" function and ".nm" version-1 FP32 format remain unchanged.

Use "load_quantized()" for ".nmqm" files.

3. Quantized formats

Format| Description
".nm"| FP32 model format, version 1
".nmqm"| Mixed FP32 and quantized model format, version 1
INT8| 8-bit signed quantized weights
INT4| 4-bit signed packed weights

Quantized tensors contain:

- Tensor shape.
- Bit width.
- Per-tensor scale.
- Element count.
- Packed quantized data.

4. ARM NEON acceleration

GeMind provides two quantized execution paths.

Portable backend

- Uses scalar C++ operations.
- Supports INT8 and INT4.
- Can run without ARM NEON.

ARM NEON backend

- INT8 processes groups of eight weights using NEON vector operations.
- INT4 unpacks groups of eight signed values before NEON computation.
- Remaining elements are handled by scalar operations.
- Selected automatically when compiled with "NANOMIND_ENABLE_NEON=ON" and the compiler supports NEON.

The NEON backend accelerates quantized dot-product operations. It does not mean every operation in the inference engine uses SIMD.

5. KV Cache and generation

Quantized models support:

- Standard forward inference.
- Cached forward inference.
- ModelRunner state.
- KV Cache integration.
- Cached generation using quantized weights.

6. Implementation limitations

- Quantization uses symmetric per-tensor scaling, not group-wise scaling.
- INT4 may introduce greater accuracy loss than INT8.
- INT4 decoding includes unpacking overhead.
- Performance depends on CPU architecture, matrix dimensions, compiler, and memory bandwidth.
- NEON acceleration does not guarantee every workload will be faster.
- Accuracy and output quality must be validated with a real pretrained model and representative prompts.

7. Benchmark

Build the quantized benchmark:

cmake --build build -j1 --target quantized_benchmark

Run:

./build/quantized_benchmark 8 64 64 100

For ARM NEON:

cmake --build build-neon -j1 --target quantized_benchmark
./build-neon/quantized_benchmark 8 64 64 100

Arguments:

quantized_benchmark [rows] [inner] [cols] [iterations]

Benchmark results are hardware- and workload-dependent.

---

GeMind 0.7.0
