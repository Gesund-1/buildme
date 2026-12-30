cmake_minimum_required(VERSION 3.16)

project(gemind_native LANGUAGES CXX)

find_package(Threads REQUIRED)

add_library(gemind_neural SHARED
    system/native/gemind_neural.cpp
)

add_library(gemind_neural_v2 SHARED
    system/native/gemind_neural_v2.cpp
)

add_library(gemind_neural_v3 SHARED
    system/native/gemind_neural_v3.cpp
)

foreach(target
    gemind_neural
    gemind_neural_v2
    gemind_neural_v3
)
    target_compile_features(${target} PRIVATE cxx_std_11)

    set_target_properties(${target} PROPERTIES
        CXX_VISIBILITY_PRESET default
        VISIBILITY_INLINES_HIDDEN OFF
    )

    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${target} PRIVATE
            -O2
            -fno-exceptions
            -fno-rtti
        )
    endif()

    target_link_libraries(${target} PRIVATE Threads::Threads)
endforeach()

set_target_properties(gemind_neural PROPERTIES
    OUTPUT_NAME gemind_neural
)

set_target_properties(gemind_neural_v2 PROPERTIES
    OUTPUT_NAME gemind_neural_v2
)

set_target_properties(gemind_neural_v3 PROPERTIES
    OUTPUT_NAME gemind_neural_v3
)
