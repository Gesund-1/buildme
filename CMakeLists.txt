cmake_minimum_required(VERSION 3.16)

project(GeMind
    VERSION 0.7.0
    DESCRIPTION "Lightweight ARM32 LLM Inference Engine"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(-Wall -Wextra -O2)

option(NANOMIND_ENABLE_NEON
    "Enable ARM NEON matrix multiplication"
    OFF
)

if(NANOMIND_ENABLE_NEON)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64|AARCH64")
        add_compile_definitions(NANOMIND_USE_NEON)
    else()
        include(CheckCXXCompilerFlag)
        check_cxx_compiler_flag(
            "-mfpu=neon"
            NANOMIND_COMPILER_SUPPORTS_NEON
        )

        if(NANOMIND_COMPILER_SUPPORTS_NEON)
            add_compile_options(-mfpu=neon)
            add_compile_definitions(NANOMIND_USE_NEON)
        else()
            message(FATAL_ERROR
                "Compiler does not support -mfpu=neon"
            )
        endif()
    endif()
endif()

include_directories(${PROJECT_SOURCE_DIR}/include)

set(NANOMIND_CORE_SOURCES
    src/tensor.cpp
    src/memory_profiler.cpp
    src/memory_pool.cpp
    src/autograd.cpp
    src/optimizer.cpp
    src/training.cpp
    src/scheduler.cpp
    src/cpu_backend.cpp
    src/neural.cpp
    src/transformer.cpp
    src/tokenizer.cpp
    src/dataset.cpp
    src/text_preprocessor.cpp
    src/vocabulary_builder.cpp
    src/tokenizer_training.cpp
    src/tokenized_dataset.cpp
    src/batch_generator.cpp
    src/dataset_stream.cpp
    src/model_loader.cpp
    src/gemind_container.cpp
    src/gemind_packager.cpp
    src/gemind_model_loader.cpp
    src/quantization.cpp
    src/quantized_backend.cpp
    src/generation.cpp
    src/chat_runtime.cpp
    src/chat_template.cpp
    src/cached_chat_runtime.cpp
    src/chat_session_manager.cpp
    src/cli_commands.cpp
    src/model_runner.cpp
    src/safetensors_reader.cpp
    src/llama_importer.cpp
)

find_package(PkgConfig REQUIRED)
pkg_check_modules(ICU REQUIRED IMPORTED_TARGET icu-uc icu-i18n)

add_library(nanomind_core STATIC ${NANOMIND_CORE_SOURCES})
target_link_libraries(nanomind_core PUBLIC PkgConfig::ICU)

target_include_directories(nanomind_core PUBLIC
    ${PROJECT_SOURCE_DIR}/include
)

add_executable(gemind src/main.cpp)
target_link_libraries(gemind PRIVATE nanomind_core)

add_executable(gemind_quantize src/quantize_main.cpp)

add_executable(gemind_import tools/gemind_import.cpp)
target_link_libraries(gemind_import PRIVATE nanomind_core)

target_link_libraries(gemind_quantize PRIVATE nanomind_core)

enable_testing()

# Phase 31.8A: Native Safetensors reader
add_executable(test_safetensors_reader tests/test_safetensors_reader.cpp)
target_link_libraries(test_safetensors_reader PRIVATE nanomind_core)
add_test(NAME safetensors_reader_tests COMMAND test_safetensors_reader)

# Phase 31.8C: Hugging Face Llama Safetensors importer
add_executable(test_llama_importer tests/test_llama_importer.cpp)
target_link_libraries(test_llama_importer PRIVATE nanomind_core)
add_test(NAME llama_importer_tests COMMAND test_llama_importer)
set_tests_properties(llama_importer_tests PROPERTIES
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

set_tests_properties(safetensors_reader_tests PROPERTIES
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)


# Phase 26: GeMind single-file container
add_executable(test_gemind_container tests/test_gemind_container.cpp)
target_link_libraries(test_gemind_container PRIVATE nanomind_core)
add_test(NAME gemind_container_tests COMMAND test_gemind_container)

# Phase 27: Single-file model packager
add_executable(test_gemind_packager tests/test_gemind_packager.cpp)
target_link_libraries(test_gemind_packager PRIVATE nanomind_core)
add_test(NAME gemind_packager_tests COMMAND test_gemind_packager)

# Phase 28: Single-file runtime loader
add_executable(test_gemind_model_loader tests/test_gemind_model_loader.cpp)
target_link_libraries(test_gemind_model_loader PRIVATE nanomind_core)
add_test(NAME gemind_model_loader_tests COMMAND test_gemind_model_loader)


# Phase 1: Tensor Engine
add_executable(test_tensor tests/test_tensor.cpp)
target_link_libraries(test_tensor PRIVATE nanomind_core)
add_test(NAME tensor_tests COMMAND test_tensor)

# Phase 2: Neural Operations
add_executable(test_neural tests/test_neural.cpp)
target_link_libraries(test_neural PRIVATE nanomind_core)
add_test(NAME neural_tests COMMAND test_neural)

# Phase 3: Transformer
add_executable(test_transformer tests/test_transformer.cpp)
target_link_libraries(test_transformer PRIVATE nanomind_core)
add_test(NAME transformer_tests COMMAND test_transformer)

# Phase 4: Tokenizer
add_executable(test_tokenizer tests/test_tokenizer.cpp)
target_link_libraries(test_tokenizer PRIVATE nanomind_core)
add_test(NAME tokenizer_tests COMMAND test_tokenizer)
set_tests_properties(tokenizer_tests PROPERTIES
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

# Phase 5: Model Loader
add_executable(test_model_loader tests/test_model_loader.cpp)
target_link_libraries(test_model_loader PRIVATE nanomind_core)
add_test(NAME model_loader_tests COMMAND test_model_loader)
set_tests_properties(model_loader_tests PROPERTIES
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

# Phase 6: Quantization
add_executable(test_quantization tests/test_quantization.cpp)
target_link_libraries(test_quantization PRIVATE nanomind_core)
add_test(NAME quantization_tests COMMAND test_quantization)
set_tests_properties(quantization_tests PROPERTIES
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

# Phase 7: Generation
add_executable(test_generation tests/test_generation.cpp)
target_link_libraries(test_generation PRIVATE nanomind_core)
add_test(NAME generation_tests COMMAND test_generation)

# Phase 8: Chat Runtime
add_executable(test_chat_runtime tests/test_chat_runtime.cpp)
target_link_libraries(test_chat_runtime PRIVATE nanomind_core)
add_test(NAME chat_runtime_tests COMMAND test_chat_runtime)

# Phase 9: Model Runner
add_executable(test_model_runner tests/test_model_runner.cpp)
target_link_libraries(test_model_runner PRIVATE nanomind_core)
add_test(NAME model_runner_tests COMMAND test_model_runner)
set_tests_properties(model_runner_tests PROPERTIES
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

# Phase 10: CPU Backend
add_executable(test_cpu_backend tests/test_cpu_backend.cpp)
target_link_libraries(test_cpu_backend PRIVATE nanomind_core)
add_test(NAME cpu_backend_tests COMMAND test_cpu_backend)

# CPU benchmark
add_executable(gemind_benchmark bench/benchmark.cpp)
target_link_libraries(gemind_benchmark PRIVATE nanomind_core)



# Phase 12: Cached Chat Runtime
add_executable(
    test_cached_chat_runtime
    tests/test_cached_chat_runtime.cpp
)
target_link_libraries(
    test_cached_chat_runtime
    PRIVATE nanomind_core
)
add_test(
    NAME cached_chat_runtime_tests
    COMMAND test_cached_chat_runtime
)

# Phase 19.7: Chat Template
add_executable(
    test_chat_template
    tests/test_chat_template.cpp
)
target_link_libraries(
    test_chat_template
    PRIVATE nanomind_core
)
add_test(
    NAME chat_template_tests
    COMMAND test_chat_template
)

# Phase 19.6: Chat Session Manager
add_executable(
    test_chat_session_manager
    tests/test_chat_session_manager.cpp
)
target_link_libraries(
    test_chat_session_manager
    PRIVATE nanomind_core
)
add_test(
    NAME chat_session_manager_tests
    COMMAND test_chat_session_manager
)

# Phase 13: Quantized Inference Kernels
add_executable(
    test_quantized_backend
    tests/test_quantized_backend.cpp
)
target_link_libraries(
    test_quantized_backend
    PRIVATE nanomind_core
)
add_test(
    NAME quantized_backend_tests
    COMMAND test_quantized_backend
)

# Phase 14: Quantized ModelRunner integration
add_executable(
    test_quantized_model_runner
    tests/test_quantized_model_runner.cpp
)
target_link_libraries(
    test_quantized_model_runner
    PRIVATE nanomind_core
)
add_test(
    NAME quantized_model_runner_tests
    COMMAND test_quantized_model_runner
)

# Quantized ModelRunner integration tests are included in the test suite above.

# Phase 16: Autograd
add_executable(test_autograd tests/test_autograd.cpp)
target_link_libraries(test_autograd PRIVATE nanomind_core)
add_test(NAME autograd_tests COMMAND test_autograd)

# Phase 16.2: Cross Entropy Loss
add_executable(test_cross_entropy tests/test_cross_entropy.cpp)
target_link_libraries(test_cross_entropy PRIVATE nanomind_core)
add_test(NAME cross_entropy_tests COMMAND test_cross_entropy)

# Phase 16.3: Adam Optimizer
add_executable(test_optimizer tests/test_optimizer.cpp)
target_link_libraries(test_optimizer PRIVATE nanomind_core)
add_test(NAME optimizer_tests COMMAND test_optimizer)

# Phase 16.4: Linear Autograd
add_executable(test_linear tests/test_linear.cpp)
target_link_libraries(test_linear PRIVATE nanomind_core)
add_test(NAME linear_tests COMMAND test_linear)

# Phase 16.5: Training Engine
add_executable(test_training tests/test_training.cpp)
target_link_libraries(test_training PRIVATE nanomind_core)
add_test(NAME training_tests COMMAND test_training)

# Phase 16.6: Mini-batch Training
add_executable(test_batch_training tests/test_batch_training.cpp)
target_link_libraries(test_batch_training PRIVATE nanomind_core)
add_test(NAME batch_training_tests COMMAND test_batch_training)

# Phase 16.7: Numerical Gradient Checking
add_executable(test_gradient_check tests/test_gradient_check.cpp)
target_link_libraries(test_gradient_check PRIVATE nanomind_core)
add_test(NAME gradient_check_tests COMMAND test_gradient_check)

add_executable(test_gradient_clipping tests/test_gradient_clipping.cpp)
target_link_libraries(test_gradient_clipping PRIVATE nanomind_core)
add_test(NAME gradient_clipping_tests COMMAND test_gradient_clipping)

# Phase 16.9: Learning Rate Scheduler
add_executable(test_scheduler tests/test_scheduler.cpp)
target_link_libraries(test_scheduler PRIVATE nanomind_core)
add_test(NAME scheduler_tests COMMAND test_scheduler)

# Phase 16.10: Training Engine Scheduler Integration
add_executable(test_scheduler_integration tests/test_scheduler_integration.cpp)
target_link_libraries(test_scheduler_integration PRIVATE nanomind_core)
add_test(NAME scheduler_integration_tests COMMAND test_scheduler_integration)

# Phase 17.1: Dataset Loader
add_executable(test_dataset tests/test_dataset.cpp)
target_link_libraries(test_dataset PRIVATE nanomind_core)
add_test(NAME dataset_tests COMMAND test_dataset)
set_tests_properties(dataset_tests PROPERTIES
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

# Phase 17.2: Text Preprocessor
add_executable(test_text_preprocessor tests/test_text_preprocessor.cpp)
target_link_libraries(test_text_preprocessor PRIVATE nanomind_core)
add_test(NAME text_preprocessor_tests COMMAND test_text_preprocessor)

# Phase 17.3: Vocabulary Builder
add_executable(test_vocabulary_builder tests/test_vocabulary_builder.cpp)
target_link_libraries(test_vocabulary_builder PRIVATE nanomind_core)
add_test(NAME vocabulary_builder_tests COMMAND test_vocabulary_builder)
set_tests_properties(vocabulary_builder_tests PROPERTIES
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

# Phase 17.4: Tokenizer Training Integration
add_executable(test_tokenizer_training tests/test_tokenizer_training.cpp)
target_link_libraries(test_tokenizer_training PRIVATE nanomind_core)
add_test(NAME tokenizer_training_tests COMMAND test_tokenizer_training)
set_tests_properties(tokenizer_training_tests PROPERTIES
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

# Phase 17.5: Dataset Tokenization
add_executable(test_tokenized_dataset tests/test_tokenized_dataset.cpp)
target_link_libraries(test_tokenized_dataset PRIVATE nanomind_core)
add_test(NAME tokenized_dataset_tests COMMAND test_tokenized_dataset)
set_tests_properties(tokenized_dataset_tests PROPERTIES
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

# Phase 17.6: Mini-batch Generator
add_executable(test_batch_generator tests/test_batch_generator.cpp)
target_link_libraries(test_batch_generator PRIVATE nanomind_core)
add_test(NAME batch_generator_tests COMMAND test_batch_generator)
set_tests_properties(batch_generator_tests PROPERTIES
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

# Phase 17.7: Dataset Streaming & Tokenization Pipeline
add_executable(test_dataset_stream tests/test_dataset_stream.cpp)
target_link_libraries(test_dataset_stream PRIVATE nanomind_core)
add_test(NAME dataset_stream_tests COMMAND test_dataset_stream)
set_tests_properties(dataset_stream_tests PROPERTIES
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

# Phase 18.1: Tensor Memory Profiler
add_executable(test_memory_profiler tests/test_memory_profiler.cpp)
target_link_libraries(test_memory_profiler PRIVATE nanomind_core)
add_test(NAME memory_profiler_tests COMMAND test_memory_profiler)

# Phase 18.2: Tensor In-place Memory Optimization
add_executable(test_tensor_inplace tests/test_tensor_inplace.cpp)
target_link_libraries(test_tensor_inplace PRIVATE nanomind_core)
add_test(NAME tensor_inplace_tests COMMAND test_tensor_inplace)

# Phase 18.3: Tensor Memory Reuse
add_executable(test_tensor_reuse tests/test_tensor_reuse.cpp)
target_link_libraries(test_tensor_reuse PRIVATE nanomind_core)
add_test(NAME tensor_reuse_tests COMMAND test_tensor_reuse)

# Phase 18.4: Memory Pool Allocator
add_executable(test_memory_pool tests/test_memory_pool.cpp)
target_link_libraries(test_memory_pool PRIVATE nanomind_core)
add_test(NAME memory_pool_tests COMMAND test_memory_pool)

# Phase 18.5: Memory and Performance Benchmark
add_executable(memory_benchmark bench/memory_benchmark.cpp)
target_link_libraries(memory_benchmark PRIVATE nanomind_core)

# Phase 19.8: Demo Tokenizer Creator
add_executable(create_demo_tokenizer tools/create_demo_tokenizer.cpp)
target_link_libraries(create_demo_tokenizer PRIVATE nanomind_core)

# Phase 19.8: CLI Command Tests
add_executable(test_cli_commands tests/test_cli_commands.cpp)
target_link_libraries(test_cli_commands PRIVATE nanomind_core)
add_test(NAME cli_commands_tests COMMAND test_cli_commands)

# Phase 20.1: Demo Model Creator
add_executable(create_demo_model tools/create_demo_model.cpp)
target_link_libraries(create_demo_model PRIVATE nanomind_core)

# Phase 20.1: Quantized Benchmark
add_executable(quantized_benchmark bench/quantized_benchmark.cpp)
target_link_libraries(quantized_benchmark PRIVATE nanomind_core)

message(STATUS "------------------------------------")
message(STATUS "GeMind Build Configuration")
message(STATUS "Version: 0.7.0")
message(STATUS "C++ Standard: C++17")
list(LENGTH NANOMIND_CORE_SOURCES NANOMIND_MODULE_COUNT)
message(STATUS "Modules: ${NANOMIND_MODULE_COUNT}")
get_property(NANOMIND_TEST_LIST DIRECTORY PROPERTY TESTS)
list(LENGTH NANOMIND_TEST_LIST NANOMIND_TEST_COUNT)
message(STATUS "Test Suites: ${NANOMIND_TEST_COUNT}")
message(STATUS "Target: ARM32 / ARM64")
message(STATUS "CPU Backend: Enabled")
message(STATUS "NEON: ${NANOMIND_ENABLE_NEON}")
message(STATUS "Transformer Model Runner: Enabled")
message(STATUS "GQA: Enabled")
message(STATUS "RoPE: Enabled")
message(STATUS "Quantization: INT8 / INT4 inference + mixed model format")
message(STATUS "Benchmark: Enabled")
message(STATUS "------------------------------------")

# Phase 21: KV Cache Performance Benchmark
add_executable(kv_cache_benchmark bench/kv_cache_benchmark.cpp)
target_link_libraries(kv_cache_benchmark PRIVATE nanomind_core)


add_executable(gemind_pack tools/gemind_pack.cpp)
target_link_libraries(gemind_pack PRIVATE nanomind_core)

add_executable(test_gemind_generation
    tools/test_gemind_generation.cpp
)
target_link_libraries(test_gemind_generation PRIVATE nanomind_core)
