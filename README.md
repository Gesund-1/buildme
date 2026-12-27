

# GeMind

**GeMind 0.7.0** is a lightweight C++17 language-model inference and training engine designed for ARM32 and ARM64 devices.

## Features

- Tensor engine and neural network operations.
- Transformer model runner.
- Grouped Query Attention (GQA).
- Rotary Positional Embeddings (RoPE).
- FP32 model inference.
- INT8 and INT4 quantized model inference.
- Portable C++ and ARM NEON CPU backends.
- KV Cache and cached chat runtime.
- Tokenizer and vocabulary management.
- Dataset processing and tokenization.
- Training, optimizers, and learning-rate schedulers.
- Interactive command-line chat interface.
- Automated test suite.

## Requirements

- C++17 compiler.
- CMake 3.16 or newer.
- Android Termux or compatible Linux.
- ARM32 or ARM64 processor.

## Build on Termux

Install dependencies:

```bash
pkg update
pkg install clang cmake make
````

Build Portable C++:

```bash
cd ~/gemind
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DNANOMIND_ENABLE_NEON=OFF
cmake --build build -j1
```

### ARM NEON Build

```bash
cd ~/gemind
cmake -S . -B build-neon -DCMAKE_BUILD_TYPE=Release -DNANOMIND_ENABLE_NEON=ON
cmake --build build-neon -j1
```

### Run Tests

```bash
ctest --test-dir build --output-on-failure
```

NEON tests:

```bash
ctest --test-dir build-neon --output-on-failure
```

### Run GeMind

```bash
./build/gemind model.nm demo-tokenizer.nmv
```

### CLI Commands

| Command                   | Description                |
| ------------------------- | -------------------------- |
| /help                     | Show available commands    |
| /reset                    | Clear conversation history |
| /settings                 | Show generation settings   |
| /temp VALUE               | Change temperature         |
| /top_k VALUE              | Change Top-K               |
| /top_p VALUE              | Change Top-P               |
| /max_tokens VALUE         | Change generation length   |
| /repetition_penalty VALUE | Change repetition penalty  |
| /greedy                   | Enable greedy decoding     |
| /sample                   | Enable sampling            |
| /exit                     | Exit GeMind              |

### Model Formats

| Extension | Description                                 |
| --------- | ------------------------------------------- |
| .nm       | FP32 model format, version 1                |
| .nmqm     | Mixed FP32/INT8/INT4 quantized model format |
| .nmv      | GeMind tokenizer vocabulary format        |

Model and tokenizer vocabulary configurations must match.

### Quantization

Build converter:

```bash
cmake --build build --target gemind_quantize -j1
```

Convert to INT8:

```bash
./build/gemind_quantize model.nm model-int8.nmqm 8
```

Convert to INT4:

```bash
./build/gemind_quantize model.nm model-int4.nmqm 4
```

See README_QUANTIZED.md.

### Benchmarks

```bash
cmake --build build --target quantized_benchmark -j1
./build/quantized_benchmark 8 64 64 100
```

Arguments: batch size, input features, output features, repetitions.

### Demo Model

Build the demo model generator:

```bash
cmake --build build --target create_demo_model -j1
```

The demo model is for testing. It is not a pretrained conversational language model.

### Project Structure

```text
gemind/
├── bench/
├── include/
├── src/
├── tests/
├── tools/
├── CMakeLists.txt
├── README.md
└── README_QUANTIZED.md
```

### Current Limitations

* Uses custom `.nm`, `.nmqm`, and `.nmv` formats.

* GGUF compatibility is not currently available.

* Real pretrained models require a supported architecture and tokenizer.

* The included demo model cannot perform meaningful general-purpose chat.

* Quantization accuracy must be validated using representative models.

* Performance depends on CPU architecture and compiler configuration.

### Version

0.7.0
