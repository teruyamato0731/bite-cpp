set(BITE_TEST_SOURCES
    test_integer.cpp
    test_scalar.cpp
    test_bitset.cpp
    test_composite.cpp
    test_schema.cpp
    test_custom_codec.cpp
    test_archive_elements.cpp
    test_errors.cpp
    test_decode_into.cpp
    test_optional.cpp
    test_variant.cpp
    test_span.cpp
    test_string_view.cpp
    test_inplace_vector.cpp
    test_sequence_regression.cpp
    test_primitive_decode.cpp
    test_primitive_encode.cpp
    test_compile_time.cpp
    test_constraints.cpp
    test_cursor.cpp
    headers/bite.cpp
    headers/codec.cpp
    headers/error.cpp
    headers/reader.cpp
    headers/schema.cpp
    headers/type_traits.cpp
    headers/writer.cpp
)

add_executable(bite_tests ${BITE_TEST_SOURCES})

target_link_libraries(
    bite_tests
    PRIVATE
        bite::bite
        GTest::gtest_main
)

target_compile_options(
    bite_tests
    PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Wconversion;-Wsign-conversion>
)

include(GoogleTest)
gtest_discover_tests(bite_tests)

# Compile the positive control and reject each invalid archive invocation.
# These compiler-diagnostic tests use the GCC/Clang command-line interface.
if(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$" AND NOT MSVC)
    set(BITE_NEGATIVE_STANDARD "${CMAKE_CXX_STANDARD}")
    if(NOT BITE_NEGATIVE_STANDARD OR BITE_NEGATIVE_STANDARD LESS 23)
        set(BITE_NEGATIVE_STANDARD 23)
    endif()
    add_test(
        NAME bite_custom_codec_compile_fail
        COMMAND "${CMAKE_COMMAND}"
            "-DCXX=${CMAKE_CXX_COMPILER}"
            "-DSTANDARD=${BITE_NEGATIVE_STANDARD}"
            "-DINCLUDE_DIR=${PROJECT_SOURCE_DIR}/include"
            "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/custom_codec_negative.cpp"
            "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/custom_codec_negative.o"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/check_custom_codec_negative.cmake"
    )
endif()
